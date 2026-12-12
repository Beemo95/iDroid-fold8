// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_cpa.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using idroid::duo_cpa::emulate;
static constexpr uint64_t hi = 0x1800000000ull;  // vm::kGuestHi
static uint32_t addop(bool sub, unsigned d, unsigned n, unsigned m, unsigned shift) {
  return (sub ? 0xda002000u : 0x9a002000u) | (m << 16) | (shift << 10) | (n << 5) | d;
}
static uint32_t mulop(bool sub, unsigned d, unsigned n, unsigned m, unsigned a) {
  return (sub ? 0x9b608000u : 0x9b600000u) | (m << 16) | (a << 10) | (n << 5) | d;
}
int main() {
  uint64_t r[31]{}, sp = 0x500010000ull;
  r[8] = 0x100000000ull; r[11] = 7;
  assert(emulate(0x9a0b2909u, r, sp, hi) && r[9] == 0x10000001cull);
  for (unsigned shift = 0; shift < 8; ++shift) {
    assert(emulate(addop(false, 9, 8, 11, shift), r, sp, hi));
    assert(r[9] == r[8] + (7ull << shift));
    assert(emulate(addop(true, 9, 8, 11, shift), r, sp, hi));
    assert(r[9] == r[8] - (7ull << shift));
  }
  r[11] = uint64_t(-7);
  assert(emulate(addop(false, 9, 8, 11, 2), r, sp, hi) && r[9] == r[8] - 28);
  assert(emulate(addop(true, 9, 8, 11, 2), r, sp, hi) && r[9] == r[8] + 28);
  r[2] = 16;
  assert(emulate(addop(false, 31, 31, 2, 0), r, sp, hi) && sp == 0x500010010ull);
  assert(emulate(addop(true, 31, 31, 2, 0), r, sp, hi) && sp == 0x500010000ull);
  assert(emulate(addop(false, 9, 31, 31, 7), r, sp, hi) && r[9] == sp);
  r[1] = 3; r[2] = 5; r[3] = 0x110000000ull;
  assert(emulate(mulop(false, 0, 1, 2, 3), r, sp, hi) && r[0] == r[3] + 15);
  assert(emulate(mulop(true, 0, 1, 2, 3), r, sp, hi) && r[0] == r[3] - 15);
  r[2] = uint64_t(-5);
  assert(emulate(mulop(false, 0, 1, 2, 3), r, sp, hi) && r[0] == r[3] - 15);
  assert(emulate(mulop(true, 0, 1, 2, 3), r, sp, hi) && r[0] == r[3] + 15);
  assert(emulate(mulop(false, 31, 1, 31, 3), r, sp, hi) && sp == 0x500010000ull);
  assert(emulate(mulop(false, 3, 1, 2, 3), r, sp, hi) && r[3] == 0x10ffffff1ull);
  r[4] = hi; r[5] = 1; r[6] = 0; r[7] = 0xff00000100000000ull;
  r[12] = 0x7fffffffffffffffull; r[13] = 2;
  uint64_t before[31]; std::memcpy(before, r, sizeof r); const auto oldsp = sp;
  const uint32_t rejected[] = {addop(false, 0, 4, 5, 0), addop(true, 0, 6, 5, 0),
      addop(false, 0, 7, 5, 0), addop(false, 0, 8, 12, 7),
      mulop(false, 0, 12, 13, 8), mulop(true, 0, 13, 13, 6), 0xd503201fu, 0x8b010000u};
  for (auto insn : rejected) {
    assert(!emulate(insn, r, sp, hi));
    assert(std::memcmp(before, r, sizeof r) == 0 && sp == oldsp);
  }
  assert(!emulate(addop(false, 0, 8, 5, 0), r, sp, uint64_t{1} << 56));
  assert(std::memcmp(before, r, sizeof r) == 0 && sp == oldsp);
  std::puts("duo_cpa_test PASS");
}
