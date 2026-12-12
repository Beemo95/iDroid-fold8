// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_macho.h"
#include "duo_entry.h"
#include "loader.h"
#include "path.h"
#include "trap.h"
#include "vm.h"
#include <cerrno>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace idroid::duo_macho {
namespace {
struct File { int fd; ~File() { if (fd>=0) close(fd); } };
bool read_all(int fd, void* data, size_t n, uint64_t off) {
  auto* p=static_cast<uint8_t*>(data);
  while(n) {
    ssize_t k=pread(fd,p,n,static_cast<off_t>(off));
    if(k<0 && errno==EINTR) continue;
    if(k<=0) return false;
    p+=k; n-=static_cast<size_t>(k); off+=static_cast<uint64_t>(k);
  }
  return true;
}
}
// Caller owns the reserved VM exclusively and must abandon it on failure.
// No dyld fixups or guest execution here. TLS reads are rewritten in code sections.
bool map_image(const char* guest, uint32_t type, loader::Image& out) {
  char host[path::kMax];
  if(path::resolve(guest,true,host)) return false;
  File file{open(host,O_RDONLY|O_CLOEXEC|O_NONBLOCK|O_NOFOLLOW)};
  struct stat st{};
  uint8_t header[32];
  if(file.fd<0 || fstat(file.fd,&st) || !S_ISREG(st.st_mode) || st.st_size<32 ||
      !read_all(file.fd,header,sizeof header,0)) return false;
  const uint64_t n=32+rd(header+20,4);
  if(n>4u*1024*1024+32 || n>static_cast<uint64_t>(st.st_size)) return false;
  std::vector<uint8_t> bytes(n);
  if(!read_all(file.fd,bytes.data(),bytes.size(),0)) return false;
  Plan plan;
  if(!parse(bytes.data(),bytes.size(),st.st_size,type,plan)) return false;
  const int32_t dev=trap::volume_dev(host);
  if(dev==-1) return false;
  uint64_t slide=0;
  if(type==7) {
    const uint64_t span=plan.high-plan.low;
    for(uint64_t a=0x104000000ull;a<=duo_entry::kStackLo-vm::kPage-span;a+=page) {
      if(vm::is_free(a,span)) {slide=a;break;}
    }
    if(!slide) return false;
  }
  for(const auto& s:plan.segments) {
    if(s.addr>UINT64_MAX-slide || !vm::range_in_guest(s.addr+slide,s.size) ||
        !vm::is_free(s.addr+slide,s.size)) return false;
  }
  for(const auto& s:plan.segments) {
    auto* dst=reinterpret_cast<uint8_t*>(s.addr+slide);
    if(mprotect(dst,s.size,PROT_READ|PROT_WRITE)) return false;
    if(s.bytes && !read_all(file.fd,dst,s.bytes,s.offset)) return false;
    if (s.prot&4) {
      for (const auto& c:plan.code)
        if (c.addr>=s.addr && c.addr-s.addr<s.size)
          duo_entry::rewrite_tls(dst+(c.addr-s.addr),c.size);
    }
    int prot=0;
    if(s.prot&1) prot|=PROT_READ;
    if(s.prot&2) prot|=PROT_WRITE;
    if(s.prot&4) prot|=PROT_EXEC;
    if(s.prot&4) __builtin___clear_cache(reinterpret_cast<char*>(dst),reinterpret_cast<char*>(dst+s.size));
    if(mprotect(dst,s.size,prot)) return false;
    vm::mark(s.addr+slide,s.size,true);
  }
  loader::Image next{};
  next.mh=plan.mh+slide;
  next.entry=type==7?plan.entry+slide:0;
  next.dev=static_cast<uint32_t>(dev); next.ino=st.st_ino;
  loader::register_file(next.dev,next.ino,guest);
  out=next; return true;
}
}
