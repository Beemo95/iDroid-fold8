// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_mapping.h"
#include <cassert>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

using namespace idroid::duo_mapping;
using idroid::duo_fixups::read_word;
using idroid::duo_fixups::write_word;
static unsigned moves, fail_move;
static int move_errno=ENOMEM;
static bool deny_exec;
extern "C" int __real_mprotect(void*,size_t,int);
extern "C" int __wrap_mprotect(void* addr,size_t len,int prot) {
  if(deny_exec && (prot&PROT_EXEC)) {deny_exec=false;errno=EACCES;return -1;}
  return __real_mprotect(addr,len,prot);
}
extern "C" void* __real_mremap(void*, size_t, size_t, int, ...);
extern "C" void* __wrap_mremap(void* old, size_t old_size, size_t new_size, int flags, ...) {
  assert(flags & MREMAP_FIXED);
  va_list ap;
  va_start(ap, flags);
  void* target = va_arg(ap, void*);
  va_end(ap);
  if (++moves == fail_move) {
    // Model failure after the kernel has removed the destination.
    assert(munmap(target, new_size) == 0);
    errno = move_errno;
    return MAP_FAILED;
  }
  return __real_mremap(old, old_size, new_size, flags, target);
}
struct State { bool busy = false; unsigned marked = 0; };
int main() {
  const long p = sysconf(_SC_PAGESIZE);
  assert(p == 4096 || p == 16384);
  const auto page = static_cast<size_t>(p);
  void* region = mmap(nullptr, page*2, PROT_NONE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
  assert(region != MAP_FAILED);
  const uint64_t base = reinterpret_cast<uintptr_t>(region), end = base + page*2;
  std::vector<uint8_t> raw(page*3);
  write_word(raw.data(), 0x100);
  write_word(raw.data()+page, 0x200);
  auto* slide = raw.data()+page*2;
  slide[0]=5; slide[4]=static_cast<uint8_t>(page); slide[5]=static_cast<uint8_t>(page>>8); slide[8]=1;
  write_word(slide+16,base);
  char path[]="/tmp/idroid-placement-XXXXXX";
  const int writer=mkstemp(path);
  assert(writer>=0 && write(writer,raw.data(),raw.size())==static_cast<ssize_t>(raw.size()));
  const int fd=open(path,O_RDONLY|O_CLOEXEC);
  assert(fd>=0 && unlink(path)==0);
  const Spec first{fd,base,page,0,page*2,26,1};
  const Spec second{fd,base+page,page,page,page*2,26,3};
  State state;
  Reservation reserve{base,end,
      [](void* ctx,uint64_t,size_t){return !static_cast<State*>(ctx)->busy;},
      [](void* ctx,uint64_t,size_t){++static_cast<State*>(ctx)->marked;},&state};
  Set set;
  assert(set.prepare({first,second},base,end,nullptr,nullptr));
  std::string detail;
  state.busy=true;
  assert(!set.install_reserved(reserve,&detail) && moves==0 && set.views().size()==2);
  assert(detail.find("occupied range")!=std::string::npos);
  state.busy=false;
  fail_move=2;
  assert(!set.install_reserved(reserve,&detail) && moves==2 && set.views().empty() && state.marked==0);
  assert(detail.find("mremap fixed")!=std::string::npos);
  // Both reserved pages still exist. First was restored to an empty anonymous page.
  assert(mprotect(region,page*2,PROT_READ)==0);
  assert(read_word(static_cast<uint8_t*>(region))==0);
  assert(read_word(static_cast<uint8_t*>(region)+page)==0);
  assert(mprotect(region,page*2,PROT_NONE)==0);
  fail_move=0;
  assert(set.prepare({second,first},base,end,nullptr,nullptr));
  assert(set.install_reserved(reserve) && set.views().empty() && state.marked==2);
  auto* data=static_cast<uint8_t*>(region);
  assert(read_word(data)==base+0x100 && read_word(data+page)==base+0x200);
  write_word(data+page,42);
  std::vector<uint8_t> check(raw.size());
  assert(pread(fd,check.data(),check.size(),0)==static_cast<ssize_t>(check.size()) && check==raw);
  assert(mprotect(region,page*2,PROT_NONE)==0);
  state.marked=0;
  fail_move=moves+1; move_errno=EINVAL;
  assert(set.prepare({first,second},base,end,nullptr,nullptr));
  assert(set.install_reserved(reserve,&detail) && detail.empty() && state.marked==2);
  assert(read_word(data)==base+0x100 && read_word(data+page)==base+0x200);
  assert(mprotect(region,page*2,PROT_NONE)==0);
  state.marked=0; fail_move=0;
  auto executable=first; executable.init_prot=5;
  assert(set.prepare({executable},base,end,nullptr,nullptr));
  deny_exec=true;
  assert(set.install_reserved(reserve,&detail) && detail.empty() && !deny_exec && state.marked==1);
  assert(read_word(data)==base+0x100);
  close(fd); close(writer);
  assert(munmap(region,page*2)==0);
  std::puts("duo_placement_test PASS");
}
