// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_scanout.h"
#include <cassert>
#include <cstdio>
using namespace idroid::duo_scanout;
int main() {
  constexpr auto w=1398u, h=2034u, stride=5632u;
  constexpr uint64_t used=uint64_t(h-1)*stride+w*4;
  assert(layout(w,h,stride,used,kBGRA,4,0,1,1,true)==Format::bgra8);
  assert(layout(w,h,stride,used,kRGBA,4,0,1,1,true)==Format::rgba8);
  assert(layout(1878,2670,1878*8,1878ull*2670*8,kRGhA,8,0,1,1,true)==Format::rgba16f);
  assert(layout(w,h,stride,used-1,kBGRA,4,0,1,1,true)==Format::invalid);
  assert(layout(w,h,w*4-1,used,kBGRA,4,0,1,1,true)==Format::invalid);
  assert(layout(w,h,UINT64_MAX,UINT64_MAX,kBGRA,4,0,1,1,true)==Format::invalid);
  assert(layout((1ull<<32)+w,h,stride,used,kBGRA,4,0,1,1,true)==Format::invalid);
  assert(layout(w,h,stride,used,0x62336138,4,0,1,1,true)==Format::invalid);
  assert(layout(w,h,stride,used,0x62336138,4,0,1,1,false)==Format::bgra8);
  assert(layout(w,h,stride,used,kBGRA,4,2,1,1,true)==Format::invalid);
  assert(layout(w,h,stride,used,kBGRA,4,0,2,1,true)==Format::invalid);
  assert(layout(w,h,stride,used,kRGhA,4,0,1,1,true)==Format::invalid);
  assert(layout(0,h,stride,used,kBGRA,4,0,1,1,true)==Format::invalid);
  uint8_t src[]={9,20,250,0}, dst[4]{};
  opaque8(src,dst,false); assert(dst[0]==250&&dst[1]==20&&dst[2]==9&&dst[3]==255);
  opaque8(src,dst,true); assert(dst[0]==9&&dst[1]==20&&dst[2]==250&&dst[3]==255);
  puts("duo_scanout_test PASS");
}
