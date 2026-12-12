// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_macho.h"
#include <cassert>
#include <cstdio>
using namespace idroid::duo_macho;
static void put(std::vector<uint8_t>& b,size_t o,uint64_t v,unsigned n=4) {
  for(unsigned i=0;i<n;++i)b[o+i]=v>>(8*i);
}
int main() {
  std::vector<uint8_t> b(32+72*2+288);
  put(b,0,0xfeedfacf);put(b,4,0x0100000c);put(b,12,7);put(b,16,3);put(b,20,b.size()-32);
  for(unsigned i=0;i<2;++i){size_t o=32+i*72;put(b,o,0x19);put(b,o+4,72);put(b,o+24,i*page,8);put(b,o+32,page,8);put(b,o+40,i*page,8);put(b,o+48,page,8);put(b,o+56,i?3:5);put(b,o+60,i?3:5);}
  size_t o=176;put(b,o,5);put(b,o+4,288);put(b,o+8,6);put(b,o+12,68);put(b,o+272,0x400,8);
  Plan p;assert(parse(b.data(),b.size(),page*2,7,p));assert(p.mh==0&&p.entry==0x400&&p.high==page*2&&p.segments.size()==2);
  auto bad=[&](size_t at,uint64_t v,unsigned n=4){auto copy=b;put(copy,at,v,n);assert(!parse(copy.data(),copy.size(),page*2,7,p));assert(p.entry==0x400);};
  bad(36,0);bad(36,73);bad(20,1);bad(104+24,0,8);bad(104+40,page*2,8);bad(32+60,7);bad(o+272,page+4,8);bad(o+12,67);bad(32+32,UINT64_MAX,8);bad(32+64,1);
  assert(!parse(b.data(),b.size()-1,page*2,7,p));
  auto code=b;
  code.insert(code.begin()+104,80,0);
  put(code,20,code.size()-32);put(code,36,152);put(code,32+64,1);
  put(code,104+32,0x400,8);put(code,104+40,0x100,8);put(code,104+48,0x400);put(code,104+64,0x80000400);
  assert(parse(code.data(),code.size(),page*2,7,p));
  assert(p.code.size()==1 && p.code[0].addr==0x400 && p.code[0].size==0x100);
  put(code,104+64,0x80000408);put(code,104+72,16);
  assert(parse(code.data(),code.size(),page*2,7,p));
  assert(p.code.size()==1 && p.code[0].size==0x100);
  put(code,104+72,0);assert(!parse(code.data(),code.size(),page*2,7,p));
  put(code,104+72,16);
  put(code,104+48,0x800);
  assert(!parse(code.data(),code.size(),page*2,7,p));
  std::puts("duo_macho_test PASS");
}
