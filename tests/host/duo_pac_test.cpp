// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_pac.h"
#include <cassert>
#include <cstdio>
using namespace idroid;
int main() {
  duo_fixups::Pointer p{};
  p.authenticated = true;
  p.target = 0x180001000;
  p.diversity = 0xabcd;
  assert(duo_pac::modifier(p, 0x180002000) == 0xabcd);
  p.address_diversity = true;
  assert(duo_pac::modifier(p, 0x180002000) == 0xabcd000180002000ull);
  assert(duo_pac::modifier(p, 0xffff000180002000ull) == 0xabcd000180002000ull);
#if !defined(__aarch64__)
  uint64_t out = 123;
  assert(!duo_pac::available());
  assert(!duo_pac::sign(nullptr, p, 0x180002000, out) && out == 123);
  std::puts("duo_pac_test PASS (modifier and non-ARM rejection; native PAC NOT RUN)");
#else
  std::puts("duo_pac_test PASS (modifier only)");
#endif
}
