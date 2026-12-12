// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_entry.h"
#include <cassert>
#include <cstdio>
using namespace idroid::duo_entry;
int main() {
  uint32_t w[]={0xd53bd060,0xd53bd07f,0xd53bd047,0xd503201f,0xd51bd040};
  assert(rewrite_tls(reinterpret_cast<uint8_t*>(w),sizeof w)==3);
  assert(w[0]==0xaa1203e0 && w[1]==0xaa1203ff && w[2]==0xaa1f03e7);
  assert(w[3]==0xd503201f && w[4]==0xd51bd040);
  assert(rewrite_tls(reinterpret_cast<uint8_t*>(w),sizeof w)==0);
  std::vector<uint8_t> data(4096,0);
  uint64_t base=0x16fff0000ull, mh=0x100004000ull, sp=0;
  assert(pack(data.data(),data.size(),base,mh,{"/sbin/launchd","arg"},{"HOME=/var/root"},{"arm64e_abi=os"},sp));
  assert(sp%16==0 && sp>=base);
  uint64_t words[9];memcpy(words,data.data()+sp-base,sizeof words);
  assert(words[0]==mh && words[1]==2 && words[4]==0 && words[6]==0 && words[8]==0);
  auto str=[&](uint64_t a){assert(a>=base && a<base+data.size());return reinterpret_cast<const char*>(data.data()+a-base);};
  assert(!strcmp(str(words[2]),"/sbin/launchd") && !strcmp(str(words[3]),"arg"));
  assert(!strcmp(str(words[5]),"HOME=/var/root") && !strcmp(str(words[7]),"arm64e_abi=os"));
  const auto before=data;uint64_t old=sp;
  assert(!pack(data.data(),data.size(),base,mh,{std::string(4096,'x')},{},{},sp));
  assert(!pack(data.data(),data.size(),base,mh,{std::string("a\0b",3)},{},{},sp));
  assert(data==before && sp==old);
  std::puts("duo_entry_test PASS");
}
