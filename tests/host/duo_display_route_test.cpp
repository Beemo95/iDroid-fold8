// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_display_route.h"
#include <cassert>
#include <cstdio>
using namespace idroid::duo_display_route;
using namespace idroid::duo_host_display;
int main() {
  Route a, b;
  assert(a.panel == kCover && !a.tagged && a.revision == 0);
  assert(a.sample(unknown) && a.tagged && a.panel == kCover && a.revision == 1);
  assert(!a.sample(cover) && a.revision == 1);
  assert(a.sample(inner) && a.panel == kInner && a.revision == 2);
  assert(a.sample(unknown) && a.panel == kCover && a.revision == 3);
  assert(b.panel == kCover && !b.tagged);
  assert(!a.sample(cover) && a.panel == kCover && a.revision == 3);
  assert(a.sample(inner) && a.panel == kInner && a.revision == 4);
  assert(kFrameMagic == 0x32464449 && kPowerMagic == 0x32504449);
  std::puts("duo_display_route_test PASS");
}
