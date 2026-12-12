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

inline bool decode(uint64_t raw, uint64_t base, uint64_t end, Pointer& out) {
  constexpr uint64_t limit = uint64_t{1} << 56;
  const uint64_t offset = raw & ((uint64_t{1} << 34) - 1);
  if (base >= end || end > limit || offset >= end - base) return false;
  Pointer p{};
  p.target = base + offset;
  p.next_bytes = static_cast<uint16_t>(((raw >> 52) & 0x7ff) * 8);
  p.authenticated = (raw >> 63) != 0;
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
inline bool relocate_page(uint8_t* page, size_t size, uint16_t start,
                          uint64_t guest_va, uint64_t base, uint64_t end,
                          Sign sign, void* context) {
  if (!page || (size != 4096 && size != 16384) || guest_va % size ||
      guest_va < base || guest_va >= end || size > end - guest_va) return false;
  if (start == 0xffff) return true;
  if (start % 8 || start > size - 8) return false;
  struct Change { size_t pos; uint64_t value; };
  std::vector<Change> changes;
  for (size_t pos = start;;) {
    Pointer p{};
    if (!decode(read_word(page + pos), base, end, p)) return false;
    uint64_t value = p.target | (uint64_t{p.high8} << 56);
    if (p.authenticated && (!sign || !sign(context, p, guest_va + pos, value))) return false;
    changes.push_back({pos, value});
    if (!p.next_bytes) break;
    if (p.next_bytes > size - 8 - pos) return false;
    pos += p.next_bytes;
  }
  for (const auto& c : changes) write_word(page + c.pos, c.value);
  return true;
}

inline uint32_t read_u32(const uint8_t* b) {
  return uint32_t{b[0]} | (uint32_t{b[1]} << 8) | (uint32_t{b[2]} << 16) | (uint32_t{b[3]} << 24);
}

// Materialize a private writable mapping using its raw Slide Info v5 table.
// On failure the caller MUST discard the private mapping; earlier pages may
// already be relocated. The source file must be opened read-only/MAP_PRIVATE.
inline bool relocate_mapping(uint8_t* mapping, size_t size, const uint8_t* slide,
                             size_t slide_size, uint64_t guest_va, uint64_t base,
                             uint64_t end, Sign sign, void* context) {
  if (!mapping || !slide || slide_size < 24 || read_u32(slide) != 5) return false;
  const size_t page = read_u32(slide + 4), count = read_u32(slide + 8);
  if ((page != 4096 && page != 16384) || !size || size % page || guest_va % page ||
      count > size / page || count > (slide_size - 24) / 2 || read_word(slide + 16) != base ||
      guest_va < base || guest_va >= end || size > end - guest_va) return false;
  for (size_t i = 0; i < count; ++i) {
    const auto* s = slide + 24 + i*2;
    const auto start = static_cast<uint16_t>(uint16_t{s[0]} | (uint16_t{s[1]} << 8));
    if (!relocate_page(mapping + i*page, page, start, guest_va + i*page, base, end, sign, context))
      return false;
  }
  return true;
}

}  // namespace idroid::duo_fixups
