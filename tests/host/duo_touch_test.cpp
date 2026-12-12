// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_touch.h"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace idroid::duo_touch;
int main() {
  unsigned panel, finger;
  for (unsigned p = 0; p < 2; ++p) {
    for (unsigned f = 0; f < 5; ++f) {
      assert(decode((p << 8) | f, true, p, panel, finger) && panel == p && finger == f);
      assert(!decode((p << 8) | f, true, 1-p, panel, finger));
    }
  }
  assert(decode(4, false, 0, panel, finger) && panel == 0 && finger == 4);
  assert(!decode(4, false, 1, panel, finger));
  assert(!decode(0x100, false, 0, panel, finger));
  assert(!decode(5, true, 0, panel, finger));
  assert(!decode(0x200, true, 0, panel, finger));
  assert(!decode(0xffffffffu, true, 0, panel, finger));
  assert(valid_coordinates(0.0f, 1.0f));
  assert(!valid_coordinates(std::numeric_limits<float>::quiet_NaN(), 0));
  assert(!valid_coordinates(0, std::numeric_limits<float>::infinity()));
  std::puts("duo_touch_test PASS");
}
