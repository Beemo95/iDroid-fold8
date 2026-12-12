// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_dynamic.h"
#include <cassert>
#include <cstdio>
#include <sys/mman.h>
#include <unistd.h>
using namespace idroid::duo_dynamic;
int main() {
  auto b = encode(0x11223344, 0x123456789abcdef0ull);
  assert(!memcmp(b.data(), "dyld_data    v3", 16));
  const uint8_t ids[] = {0x44,0x33,0x22,0x11,0,0,0,0,0xf0,0xde,0xbc,0x9a,0x78,0x56,0x34,0x12};
  assert(!memcmp(b.data()+16, ids, sizeof ids));
  assert(b[32]==80 && b[33]==0 && b[36]==0 && b[37]==1);
  assert(!strcmp(reinterpret_cast<const char*>(b.data()+80), kCryptex));
  assert(!strcmp(reinterpret_cast<const char*>(b.data()+256), kCache));
  for (size_t i=40;i<80;++i) assert(!b[i]);
  const size_t page = static_cast<size_t>(sysconf(_SC_PAGESIZE));
  void* r = mmap(nullptr,page,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
  assert(r!=MAP_FAILED);
  uint64_t addr = reinterpret_cast<uintptr_t>(r);
  assert(!place(addr+1,page,b));
  assert(!place(addr,page-1,b));
  assert(place(addr,page,b));
  assert(!memcmp(r,b.data(),b.size()));
  for (size_t i=b.size();i<page;++i) assert(!static_cast<uint8_t*>(r)[i]);
  assert(munmap(r,page)==0);
  std::puts("duo_dynamic_test PASS");
}
