// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_cache_text.h"
#include <cassert>
#include <cstdio>
using namespace idroid::duo_cache_text;
static void put(std::vector<uint8_t>& b,size_t o,uint64_t v,unsigned n=4){for(unsigned i=0;i<n;++i)b[o+i]=v>>(8*i);}
int main(){
  constexpr uint64_t a=0x180004000ull;
  std::vector<uint8_t> b(32+72+160);
  put(b,0,0xfeedfacf);put(b,4,0x0100000c);put(b,12,6);put(b,16,1);put(b,20,b.size()-32);
  put(b,32,0x19);put(b,36,b.size()-32);memcpy(b.data()+40,"__TEXT",6);
  put(b,56,a,8);put(b,64,0x4000,8);put(b,92,5);put(b,96,2);
  for(unsigned i=0;i<2;++i){size_t o=104+80*i;put(b,o+32,a+0x400+0x100*i,8);put(b,o+40,0x100,8);put(b,o+64,i?0:0x80000400);}
  std::vector<Range> r;
  assert(collect(b.data(),b.size(),a,0x4000,false,r));assert(r.size()==1&&r[0].addr==a+0x400&&r[0].size==0x100);
  auto bad=[&](size_t o,uint64_t v,unsigned n=4){auto c=b;put(c,o,v,n);assert(!collect(c.data(),c.size(),a,0x4000,false,r));assert(r.size()==1);};
  bad(36,0);bad(96,3);bad(136,a+4,8);bad(144,0x4000,8);bad(168,0x80000401);bad(56,a+4,8);bad(12,7);
  put(b,12,7);assert(collect(b.data(),b.size(),a,0x4000,true,r));
  // A real ARM64 symbol-stub section is executable S_SYMBOL_STUBS, not S_REGULAR.
  put(b,12,6);put(b,168,0x80000408);put(b,176,16);
  std::vector<Range> stubs;std::string why;
  assert(collect(b.data(),b.size(),a,0x4000,false,stubs,&why));
  assert(stubs.size()==1 && stubs[0].size==0x100 && why.empty());
  for(unsigned invalid:{0u,3u,12u}) {
    auto c=b;put(c,176,invalid);
    assert(!collect(c.data(),c.size(),a,0x4000,false,stubs,&why));
    assert(stubs.size()==1 && why.find("stub size")!=std::string::npos);
  }
  put(b,168,0x80000401);
  assert(!collect(b.data(),b.size(),a,0x4000,false,stubs,&why));
  puts("duo_cache_text_test PASS");
}
