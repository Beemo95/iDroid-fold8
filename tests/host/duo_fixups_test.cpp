// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_fixups.h"
#include <array>
#include <cassert>
#include <cstdio>

using namespace idroid::duo_fixups;
constexpr uint64_t base = 0x180000000ull, end = base + 0x100000;
struct Context { unsigned calls; bool fail; };
// Test double only: records signing metadata, never a production signer.
static bool signer(void* ctx, const Pointer& p, uint64_t storage, uint64_t& out) {
  auto& c = *static_cast<Context*>(ctx);
  ++c.calls;
  assert(p.authenticated && p.diversity == 0xabcd && p.address_diversity && p.data_key);
  assert(storage == base + 0x1008 && p.target == base + 0x200);
  if (c.fail) return false;
  out = 0x123456789abcdef0ull;
  return true;
}
int main() {
  std::array<uint8_t,4096> page{};
  constexpr uint64_t regular = 0x100 | (uint64_t{0x12} << 34) | (uint64_t{1} << 52);
  constexpr uint64_t auth = 0x200 | (uint64_t{0xabcd} << 34) | (uint64_t{1} << 50) |
      (uint64_t{1} << 51) | (uint64_t{1} << 63);
  write_word(page.data(), regular);
  write_word(page.data()+8, auth);
  const auto original = page;
  assert(!relocate_page(page.data(),page.size(),0,base+0x1000,base,end,nullptr,nullptr));
  assert(page == original);
  Context ctx{0,true};
  assert(!relocate_page(page.data(),page.size(),0,base+0x1000,base,end,signer,&ctx));
  assert(page == original && ctx.calls == 1);
  ctx.fail = false;
  assert(relocate_page(page.data(),page.size(),0,base+0x1000,base,end,signer,&ctx));
  assert(read_word(page.data()) == ((base+0x100) | (uint64_t{0x12} << 56)));
  assert(read_word(page.data()+8) == 0x123456789abcdef0ull && ctx.calls == 2);
  page = original;
  write_word(page.data()+8,auth | (uint64_t{0x7ff} << 52));
  auto bad = page;
  assert(!relocate_page(page.data(),page.size(),0,base+0x1000,base,end,signer,&ctx));
  assert(page == bad);
  assert(!relocate_page(page.data(),page.size(),1,base+0x1000,base,end,signer,&ctx));
  assert(!relocate_page(page.data(),page.size(),0,base+1,base,end,signer,&ctx));
  assert(relocate_page(page.data(),page.size(),0xffff,base+0x1000,base,end,nullptr,nullptr));
  assert(page == bad);
  Pointer p{};
  assert(decode((uint64_t{1}<<63)|0x200,base,end,p) && p.authenticated && !p.data_key && !p.address_diversity);
  assert(!decode(uint64_t{1}<<42,base,end,p));
  assert(!decode(end-base,base,end,p));
  assert(!decode(0,base,base,p));
  std::array<uint8_t,16384> big{};
  write_word(big.data()+16376,0x800);
  assert(relocate_page(big.data(),big.size(),16376,base+0x4000,base,end,nullptr,nullptr));
  assert(read_word(big.data()+16376)==base+0x800);
  std::array<uint8_t,8192> mapping{};
  std::array<uint8_t,28> slide{};
  slide[0] = 5; slide[5] = 16; slide[8] = 2;
  write_word(slide.data()+16,base);
  slide[26] = slide[27] = 0xff;
  write_word(mapping.data(),0x300);
  write_word(mapping.data()+4096,0x400);
  assert(relocate_mapping(mapping.data(),mapping.size(),slide.data(),slide.size(),base,base,end,nullptr,nullptr));
  assert(read_word(mapping.data()) == base+0x300 && read_word(mapping.data()+4096) == 0x400);
  const auto mapped = mapping;
  slide[8] = 3;
  assert(!relocate_mapping(mapping.data(),mapping.size(),slide.data(),slide.size(),base,base,end,nullptr,nullptr));
  assert(mapping == mapped);
  slide[8] = 2;
  assert(!relocate_mapping(mapping.data(),mapping.size(),slide.data(),27,base,base,end,nullptr,nullptr));
  // value_add is independent of the shared-region boundary.
  write_word(mapping.data(),0x300);
  write_word(slide.data()+16,base+8);
  Error detail;
  assert(relocate_mapping(mapping.data(),mapping.size(),slide.data(),slide.size(),base,base,end,nullptr,nullptr,&detail));
  assert(read_word(mapping.data())==base+0x308 && !detail.reason);
  write_word(mapping.data(),0x300);
  write_word(slide.data()+16,end-0x100);
  const auto invalid=mapping;
  assert(!relocate_mapping(mapping.data(),mapping.size(),slide.data(),slide.size(),base,base,end,nullptr,nullptr,&detail));
  assert(mapping==invalid && detail.reason && detail.address==base && detail.raw==0x300 && detail.value_add==end-0x100);
  write_word(mapping.data(),(uint64_t{1}<<63)|0x300);
  write_word(slide.data()+16,base);
  assert(!relocate_mapping(mapping.data(),mapping.size(),slide.data(),slide.size(),base,base,end,nullptr,nullptr,&detail));
  assert(detail.reason && detail.address==base && detail.raw==((uint64_t{1}<<63)|0x300));
  // Exact ordinary rebase from the V68AP 24B91034 device log.
  constexpr uint64_t xbase=0x180000000ull, xend=0x3073a8000ull;
  constexpr uint64_t raw=0x100001b37ce647ull, target=0x3337ce647ull;
  constexpr uint64_t guest_end=0x1800000000ull;
  assert(!decode_at(raw,xbase,xbase,xend,p));
  assert(decode_at(raw,xbase,xbase,xend,p,guest_end));
  assert(p.target==target && !p.authenticated && p.next_bytes==8 && p.high8==0);
  assert(!decode_at(raw,xbase,xbase,xend,p,target));
  assert(!decode_at(raw|(uint64_t{1}<<42),xbase,xbase,xend,p,guest_end));
  assert(!decode_at(raw|(uint64_t{1}<<63),xbase,xbase,xend,p,guest_end));
  std::array<uint8_t,16384> real_page{};
  constexpr uint64_t page_va=0x2d568c000ull;
  constexpr size_t pos=0x3c60;
  write_word(real_page.data()+pos,raw);
  write_word(real_page.data()+pos+8,0x800);
  size_t external=0;
  assert(relocate_page_at(real_page.data(),real_page.size(),pos,page_va,xbase,xend,
                          xbase,nullptr,nullptr,&detail,guest_end,&external));
  assert(read_word(real_page.data()+pos)==target);
  assert(read_word(real_page.data()+pos+8)==xbase+0x800 && external==1);
  std::puts("duo_fixups_test PASS");
}
