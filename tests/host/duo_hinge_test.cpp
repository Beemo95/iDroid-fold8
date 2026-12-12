// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_hinge.h"
#include <cassert>
#include <cstdio>
using namespace idroid::duo_hinge;
int main() {
  Sample s;
  const uint32_t a[4] = {1, 180, open, 0}, b[4] = {1, 15, closed, 0};
  assert(!s.valid() && decode(a, s) && s.valid() && s.angle == 180);
  auto event = report(1, s);
  assert(event.size == sizeof event && event.length == 8 && event.panel == 1 && event.angle == 180);
  assert(decode(b, s) && s.posture == closed);
  const Sample previous = s;
  const uint32_t invalid[][4] = {{2,15,closed,0},{1,181,open,0},{1,0,open,0},{1,180,closed,0},
      {1,kUnknownAngle,open,0},{1,15,4,0},{1,15,closed,1}};
  for (const auto& packet : invalid) assert(!decode(packet,s) && s.same(previous));
  const uint32_t missing[4] = {1,kUnknownAngle,unknown,0}, middle[4] = {1,20,unknown,0};
  assert(decode(missing,s) && !s.valid());
  assert(decode(middle,s) && s.valid() && s.posture == unknown);
  std::puts("duo_hinge_test PASS");
}
