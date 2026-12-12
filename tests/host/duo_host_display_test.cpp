// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_host_display.h"
#include <cassert>
#include <cstdio>

using namespace idroid::duo_host_display;

int main() {
  State s;
  const uint32_t a[4] = {0, 1080, 2520, cover};
  const uint32_t b[4] = {0, 1856, 2176, inner};
  assert(kMagic == 0x44464449 && !s.valid);
  assert(decode(a, s) && s.valid && s.candidate == cover);
  State previous = s;
  assert(decode(a, s) && s.same(previous));
  assert(decode(b, s) && !s.same(previous) && s.candidate == inner);
  previous = s;
  const uint32_t invalid[][4] = {
      {0, 2176, 1856, inner}, {0, 0, 2176, inner}, {0, 320, 8193, cover},
      {0xffffffffu, 1856, 2176, inner}, {0, 1856, 2176, cover},
      {0, 1856, 2176, 3}, {0, 1400, 2000, inner}};
  for (const auto& packet : invalid) assert(!decode(packet, s) && s.same(previous));
  const uint32_t ambiguous[4] = {2, 1400, 2000, unknown};
  assert(decode(ambiguous, s) && s.display_id == 2 && s.candidate == unknown);
  assert(classify(600, 1000) == cover && classify(601, 1000) == unknown);
  assert(classify(749, 1000) == unknown && classify(750, 1000) == inner);
  std::puts("duo_host_display_test PASS");
}
