// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_entry.h"
#include "loader.h"
#include "vm.h"
#include <cerrno>
#include <cstdio>
#include <sys/mman.h>
#include <sys/random.h>

namespace idroid::duo_entry {
bool prepare_stack(const loader::Image& exe, const loader::SharedCache& cache,
                   const char* program, uint32_t thread_port, uint64_t& sp,
                   const char* const* argv, const char* const* envp) {
  if (!program || !*program || !exe.mh || !cache.base ||
      !vm::is_free(kStackLo-vm::kPage,kStackSize+vm::kPage)) return false;
  std::vector<std::string> args, env;
  auto copy=[](const char* const* src,std::vector<std::string>& dst) {
    if (!src) return true;
    for (size_t i=0;src[i];++i) {
      if (i==4096 || strnlen(src[i],4097)>4096) return false;
      dst.emplace_back(src[i]);
    }
    return true;
  };
  if(!copy(argv,args) || !copy(envp,env)) return false;
  if(!argv) args.emplace_back(program);
  if(!envp) env={"PATH=/usr/bin:/bin:/usr/sbin:/sbin","HOME=/var/root","TMPDIR=/tmp/"};
  if(args.empty()) return false;
  uint64_t rnd[4];
  auto* entropy=reinterpret_cast<uint8_t*>(rnd);
  size_t left=sizeof rnd;
  while(left) {
    ssize_t n=getrandom(entropy,left,0);
    if(n<0 && errno==EINTR) continue;
    if(n<=0) return false;
    entropy+=n; left-=static_cast<size_t>(n);
  }
  char ptr[48], bounds[100], exefile[80], dyldfile[80], port[32], guard[48], malloc_entropy[80];
  snprintf(ptr,sizeof ptr,"ptr_munge=0x%llx",(unsigned long long)rnd[0]);
  snprintf(bounds,sizeof bounds,"main_stack=0x%llx,0x%llx,0x%llx,0x0",
           (unsigned long long)kStackTop,(unsigned long long)kStackSize,(unsigned long long)kStackLo);
  snprintf(exefile,sizeof exefile,"executable_file=0x%llx,0x%llx",(unsigned long long)exe.dev,(unsigned long long)exe.ino);
  snprintf(dyldfile,sizeof dyldfile,"dyld_file=0x%llx,0x%llx",(unsigned long long)cache.dev,(unsigned long long)cache.ino);
  snprintf(port,sizeof port,"th_port=0x%x",thread_port);
  snprintf(guard,sizeof guard,"stack_guard=0x%llx",(unsigned long long)(rnd[1]&~0xffull));
  snprintf(malloc_entropy,sizeof malloc_entropy,"malloc_entropy=0x%llx,0x%llx",(unsigned long long)rnd[2],(unsigned long long)rnd[3]);
  const std::vector<std::string> apple={std::string("executable_path=")+program,ptr,bounds,exefile,dyldfile,
      "executable_cdhash=0000000000000000000000000000000000000000",
      "executable_boothash=0000000000000000000000000000000000000000","arm64e_abi=os",port,guard,malloc_entropy};
  auto* dst=reinterpret_cast<uint8_t*>(kStackLo);
  if(mprotect(dst,kStackSize,PROT_READ|PROT_WRITE)) return false;
  if(!pack(dst,kStackSize,kStackLo,exe.mh,args,env,apple,sp)) return false;
  vm::mark(kStackLo-vm::kPage,kStackSize+vm::kPage,true);
  return true;
}
}
