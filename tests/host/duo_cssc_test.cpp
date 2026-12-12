// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_cssc.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using idroid::duo_cssc::emulate;
int main() {
  uint64_t r[31]{};
  // Exact Fold8 dyld SIGILL.
  r[8]=r[1]=18;
  assert(emulate(0x9ac16d08u,r) && r[8]==18);
  for(bool wide:{false,true}) {
    const uint32_t sf=wide?0x80000000u:0;
    const uint64_t mask=wide?UINT64_MAX:UINT32_MAX;
    const uint64_t sign=wide?(1ull<<63):(1ull<<31);
    r[1]=mask; r[2]=3;
    auto reg=[&](unsigned op){return sf|0x1ac06000u|(op<<10)|(2<<16)|(1<<5);};
    auto imm=[&](unsigned op,unsigned n){return sf|0x11c00000u|(op<<18)|(n<<10)|(1<<5);};
    auto unary=[&](uint32_t op){return sf|op|(1<<5);};
    assert(emulate(reg(0),r)&&r[0]==3);
    assert(emulate(reg(1),r)&&r[0]==mask);
    assert(emulate(reg(2),r)&&r[0]==mask);
    assert(emulate(reg(3),r)&&r[0]==3);
    assert(emulate(imm(0,0x80),r)&&r[0]==mask);
    assert(emulate(imm(2,0x80),r)&&r[0]==(mask^127u));
    assert(emulate(imm(1,255),r)&&r[0]==mask);
    assert(emulate(imm(3,255),r)&&r[0]==255);
    assert(emulate(unary(0x5ac02000),r)&&r[0]==1);
    r[1]=sign;
    assert(emulate(unary(0x5ac02000),r)&&r[0]==sign);
    assert(emulate(unary(0x5ac01800),r)&&r[0]==(wide?63u:31u));
    r[1]=0;
    assert(emulate(unary(0x5ac01800),r)&&r[0]==(wide?64u:32u));
    r[1]=mask;
    assert(emulate(unary(0x5ac01c00),r)&&r[0]==(wide?64u:32u));
    assert(emulate(sf|0x1ac06c00u|(31u<<16)|(1u<<5),r)&&r[0]==0);
    r[0]=123;
    assert(emulate(reg(3)|31u,r)&&r[0]==123);
  }
  r[1]=0xffffffff00000001ull;
  assert(emulate(0x1ac06c20u,r)&&r[0]==1);
  const auto old=r[0];
  assert(!emulate(0xd503201fu,r)&&r[0]==old);
  assert(!emulate(0x9ac17000u,r)&&r[0]==old);
  std::puts("duo_cssc_test PASS");
}
