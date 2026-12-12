// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_loader.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <unistd.h>

using namespace idroid;
using duo_fixups::write_word;
using duo_fixups::read_word;
constexpr uint64_t base = 0x180000000ull, page = 0x4000;
static void put32(std::vector<uint8_t>& b, size_t p, uint32_t v) {
  for (unsigned i=0;i<4;++i) b[p+i]=static_cast<uint8_t>(v>>(i*8));
}
static void put64(std::vector<uint8_t>& b,size_t p,uint64_t v) { write_word(b.data()+p,v); }
static void header(std::vector<uint8_t>& b,uint64_t addr,uint64_t off,uint32_t prot) {
  memcpy(b.data(),"dyld_v1",7);
  put32(b,16,0x200); put32(b,20,1);
  put64(b,0x200,addr); put64(b,0x208,page); put64(b,0x210,off);
  put32(b,0x218,prot); put32(b,0x21c,prot);
}
static void write_file(const std::string& path,const std::vector<uint8_t>& b) {
  // Replace the inode instead of changing a file with a live private mapping.
  std::string temp=path+".new";
  std::ofstream f(temp,std::ios::binary|std::ios::trunc);
  f.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));
  f.close(); assert(f && rename(temp.c_str(),path.c_str())==0);
}
int main() {
  char dir[]="/tmp/idroid-loader-XXXXXX"; assert(mkdtemp(dir));
  const std::string main=std::string(dir)+"/dyld_shared_cache_arm64e_x1", sub=main+".01";
  std::vector<uint8_t> m(page),s(page*2);
  header(m,base,0,5); header(s,base+page,page,3);
  const uint8_t uuid[]={0xfc,0x6d,0x6d,0x51,0x39,0x13,0x3c,0x87,0x9f,0x9d,0xaf,0xf2,0xaf,0xe3,0xe9,0x36};
  memcpy(m.data()+0x58,uuid,16); s[0x58]=2;
  put64(m,0xe0,base); put64(m,0xe8,page*3);
  put64(m,0x78,base+0x1000); put64(m,0x80,base+0x1100);
  put64(m,0x1f0,page*2); put64(m,0x1f8,page);
  put32(m,0x1000,0xfeedfacf); put32(m,0x1004,0x0100000c);
  put32(m,0x188,0x340); put32(m,0x18c,1);
  m[0x340]=2; put64(m,0x350,page); memcpy(m.data()+0x358,".01",4);
  put32(s,0x138,0x240); put32(s,0x13c,1);
  memcpy(s.data()+0x240,s.data()+0x200,24);
  put64(s,0x258,0x300); put64(s,0x260,26);
  put32(s,0x270,3); put32(s,0x274,3);
  put32(s,0x300,5); put32(s,0x304,page); put32(s,0x308,1); put64(s,0x310,base);
  put64(s,page,0x200);
  write_file(main,m); write_file(sub,s);
  duo_mapping::Set staged; duo_loader::Info info; std::string error;
  auto prepare=[&](){return duo_loader::prepare(dir,staged,info,nullptr,nullptr,error);};
  assert(prepare());
  assert(info.base==base && info.entry==base+0x1100 && info.files==2 && info.mappings==2);
  assert(staged.views().size()==2 && read_word(staged.views()[1].data())==base+0x200);
  const auto* saved=staged.views()[1].data();
  auto reject=[&](){assert(!prepare() && !error.empty()); assert(info.entry==base+0x1100 && staged.views()[1].data()==saved && read_word(saved)==base+0x200);};
  s[0x58]=3; write_file(sub,s); reject();
  s[0x58]=2; put64(s,page,(uint64_t{1}<<63)|0x200); write_file(sub,s); reject();
  put64(s,page,0x200); write_file(sub,s);
  put64(m,0x80,base+page); write_file(main,m); reject();
  put64(m,0x80,base+0x1100); put64(m,0x1f0,page); write_file(main,m); reject();
  put64(m,0x1f0,page*2); m[0x359]='/'; write_file(main,m); reject();
  m[0x359]='0'; write_file(main,m); assert(prepare());
  staged.clear(); assert(unlink(main.c_str())==0 && unlink(sub.c_str())==0 && rmdir(dir)==0);
  std::puts("duo_loader_test PASS");
}
