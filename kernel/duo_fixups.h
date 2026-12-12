// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace idroid::duo_fixups {

// dyld_chained_ptr_arm64e_shared_cache_{rebase,auth_rebase}, Slide Info v5.
struct Pointer {
  uint64_t target;
  uint16_t diversity;
  uint16_t next_bytes;
  uint8_t high8;
  bool authenticated, address_diversity, data_key;
};

inline bool decode_at(uint64_t raw, uint64_t value_add, uint64_t base, uint64_t end, Pointer& out,
                      uint64_t plain_target_end=0) {
  constexpr uint64_t limit = uint64_t{1} << 56;
  const uint64_t offset = raw & ((uint64_t{1} << 34) - 1);
  // XNU v5 materializes ordinary rebase values by arithmetic, without requiring
  // that the resulting value name a byte in the mapped shared cache. In
  // particular a pinned X1 cache can contain an address-sized addend beyond
  // sharedRegionSize. This does not grant access to that address or map it.
  // Keep authenticated targets inside the original cache, and bound ordinary
  // values by the caller's guest-only reservation when explicitly enabled.
  const bool authenticated=(raw>>63)!=0;
  if (!plain_target_end) plain_target_end=end;
  if (base>=end || end>limit || plain_target_end<end || plain_target_end>limit ||
      value_add>=end) return false;
  const uint64_t target_end=authenticated?end:plain_target_end;
  if (offset>=target_end-value_add || value_add+offset<base) return false;
  Pointer p{};
  p.target = value_add + offset;
  p.next_bytes = static_cast<uint16_t>(((raw >> 52) & 0x7ff) * 8);
  p.authenticated = authenticated;
  if (p.authenticated) {
    p.diversity = static_cast<uint16_t>(raw >> 34);
    p.address_diversity = (raw >> 50) & 1;
    p.data_key = (raw >> 51) & 1;  // IA or DA, never the B key.
  } else {
    if ((raw >> 42) & 0x3ff) return false;
    p.high8 = static_cast<uint8_t>(raw >> 34);
  }
  out = p;
  return true;
}
inline bool decode(uint64_t raw, uint64_t base, uint64_t end, Pointer& out) {
  return decode_at(raw, base, base, end, out);
}

inline uint64_t read_word(const uint8_t* b) {
  uint64_t word = 0;
  for (unsigned i = 0; i < 8; ++i) word |= uint64_t{b[i]} << (8*i);
  return word;
}
inline void write_word(uint8_t* b, uint64_t word) {
  for (unsigned i = 0; i < 8; ++i) b[i] = static_cast<uint8_t>(word >> (8*i));
}

// Authenticated fixups require a real signer supplied by the guest runtime.
// Its storage argument is the final guest VA, not the host scratch address.
using Sign = bool (*)(void*, const Pointer&, uint64_t storage, uint64_t& result);

// Apply one raw page at its final guest VA. No writes until the whole chain
// and every signing request succeed. No execution or PAC policy is selected here.
struct Error {
  const char* reason = nullptr;
  uint64_t address = 0, raw = 0, value_add = 0;
};
inline bool relocate_page_at(uint8_t* page, size_t size, uint16_t start,
                             uint64_t guest_va, uint64_t base, uint64_t end,
                             uint64_t value_add, Sign sign, void* context, Error* error,
                             uint64_t plain_target_end=0, size_t* external_plain=nullptr) {
  auto fail=[&](const char* reason, size_t pos=0, uint64_t raw=0) {
    if(error) *error={reason,guest_va+pos,raw,value_add};
    return false;
  };
  if (!page || (size != 4096 && size != 16384) || guest_va % size ||
      guest_va < base || guest_va >= end || size > end - guest_va) return fail("invalid page range/alignment");
  if (start == 0xffff) return true;
  if (start % 8 || start > size - 8) return fail("invalid page start",start);
  struct Change { size_t pos; uint64_t value; };
  std::vector<Change> changes;
  size_t external=0;
  for (size_t pos = start;;) {
    Pointer p{};
    const uint64_t raw=read_word(page+pos);
    if (!decode_at(raw,value_add,base,end,p,plain_target_end)) return fail("invalid encoded pointer target or reserved bits",pos,raw);
    uint64_t value = p.target | (uint64_t{p.high8} << 56);
    if (p.authenticated && !sign) return fail("authenticated fixup needs signer",pos,raw);
    if (p.authenticated && !sign(context,p,guest_va+pos,value)) return fail("PAC signer rejected fixup",pos,raw);
    if (!p.authenticated && p.target>=end) ++external;
    changes.push_back({pos, value});
    if (!p.next_bytes) break;
    if (p.next_bytes > size - 8 - pos) return fail("fixup chain crosses page",pos,raw);
    pos += p.next_bytes;
  }
  for (const auto& c : changes) write_word(page + c.pos, c.value);
  if(external_plain)*external_plain+=external;
  return true;
}

inline bool relocate_page(uint8_t* page, size_t size, uint16_t start,
                          uint64_t guest_va, uint64_t base, uint64_t end,
                          Sign sign, void* context) {
  return relocate_page_at(page,size,start,guest_va,base,end,base,sign,context,nullptr);
}

inline uint32_t read_u32(const uint8_t* b) {
  return uint32_t{b[0]} | (uint32_t{b[1]} << 8) | (uint32_t{b[2]} << 16) | (uint32_t{b[3]} << 24);
}

// Materialize a private writable mapping using its raw Slide Info v5 table.
// On failure the caller MUST discard the private mapping; earlier pages may
// already be relocated. The source file must be opened read-only/MAP_PRIVATE.
inline bool relocate_mapping(uint8_t* mapping, size_t size, const uint8_t* slide,
                             size_t slide_size, uint64_t guest_va, uint64_t base,
                             uint64_t end, Sign sign, void* context, Error* error=nullptr,
                             uint64_t plain_target_end=0, size_t* external_plain=nullptr) {
  if(error) *error={};
  const uint64_t value_add=slide && slide_size>=24 ? read_word(slide+16):0;
  auto fail=[&](const char* reason) {if(error)*error={reason,guest_va,0,value_add};return false;};
  if (!mapping || !slide || slide_size < 24 || read_u32(slide) != 5) return fail("invalid slide v5 header");
  const size_t page = read_u32(slide + 4), count = read_u32(slide + 8);
  if ((page != 4096 && page != 16384) || !size || size % page || guest_va % page ||
      count > size / page || count > (slide_size - 24) / 2 || value_add >= end ||
      guest_va < base || guest_va >= end || size > end - guest_va) return fail("invalid slide table bounds or value_add");
  for (size_t i = 0; i < count; ++i) {
    const auto* s = slide + 24 + i*2;
    const auto start = static_cast<uint16_t>(uint16_t{s[0]} | (uint16_t{s[1]} << 8));
    if (!relocate_page_at(mapping + i*page,page,start,guest_va+i*page,base,end,value_add,sign,context,error,plain_target_end,external_plain))
      return false;
  }
  return true;
}

}  // namespace idroid::duo_fixups
