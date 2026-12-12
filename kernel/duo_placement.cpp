// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_mapping.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

namespace idroid::duo_mapping {

bool Set::install_reserved(const Reservation& r, std::string* error) {
  if(error) error->clear();
  auto fail=[&](const char* why,const View* v=nullptr,int err=0) {
    if(error) {
      char buf[320];
      if(v) snprintf(buf,sizeof buf,"%s: guest=%#llx size=%#zx source=%p prot=%u errno=%d (%s)",
                     why,(unsigned long long)v->address_,v->size_,static_cast<void*>(v->data_),
                     v->init_prot_,err,err?strerror(err):"none");
      else snprintf(buf,sizeof buf,"%s",why);
      *error=buf;
    }
    return false;
  };
  const long host_page=sysconf(_SC_PAGESIZE);
  if(host_page<=0 || r.begin>=r.end || !r.is_free || !r.mark_used || views_.empty())
    return fail("invalid guest reservation");
  const auto page=static_cast<uint64_t>(host_page);
  if(r.begin%page || r.end%page) return fail("unaligned guest reservation");
  uint64_t previous=r.begin;
  for(const auto& v:views_) {
    const uint64_t source=reinterpret_cast<uintptr_t>(v.data_);
    if(!v.data_ || !v.size_ || v.address_<previous || v.address_>=r.end ||
        v.size_>r.end-v.address_ || v.address_%page || v.size_%page ||
        (v.init_prot_&~7u) || (v.init_prot_&6u)==6u ||
        source>UINT64_MAX-v.size_) return fail("invalid placement range",&v);
    if(source<r.end && r.begin<source+v.size_) return fail("staging source overlaps guest reservation",&v);
    if(!r.is_free(r.context,v.address_,v.size_)) return fail("guest allocator reports occupied range",&v);
    previous=v.address_+v.size_;
  }
  // No guest threads run during installation. Every touched destination is
  // restored on failure, and allocator marks are published only at commit.
  struct Range {uint64_t addr;size_t size;};
  std::vector<Range> moved;
  moved.reserve(views_.size());
  auto rollback=[&]() {
    for(const auto& v:moved) {
      void* addr=reinterpret_cast<void*>(v.addr);
      if(mmap(addr,v.size,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE|MAP_FIXED,-1,0)!=addr)
        std::abort();
    }
    clear();
    return false;
  };
  size_t copied=0;
  for(auto& v:views_) {
    int prot=0;
    if(v.init_prot_&1) prot|=PROT_READ;
    if(v.init_prot_&2) prot|=PROT_WRITE;
    if(v.init_prot_&4) prot|=PROT_EXEC;
    void* target=reinterpret_cast<void*>(v.address_);
    // A modified file-backed RX view may be refused on Android, whereas
    // anonymous code is the existing Duo Mach-O loader's supported path.
    bool copy=false;
    if(mprotect(v.data_,v.size_,prot)!=0) {
      const int err=errno;
      if((prot&PROT_EXEC) && (err==EACCES || err==EPERM)) copy=true;
      else {fail("staged mprotect",&v,err);return rollback();}
    }
    // MREMAP_FIXED can remove the destination even if it fails.
    moved.push_back({v.address_,v.size_});
    if(!copy) {
      void* result=mremap(v.data_,v.size_,v.size_,MREMAP_MAYMOVE|MREMAP_FIXED,target);
      if(result==MAP_FAILED) {
        const int err=errno;
        if(err==EINVAL || err==EFAULT || err==EPERM || err==EACCES) copy=true;
        else {fail("mremap fixed",&v,err);return rollback();}
      } else {
        if(result!=target) std::abort();
        v.data_=nullptr;
      }
    }
    if(copy) {
      // Copy only the view that failed the fast path. Never map RWX, never
      // modify the firmware, and never overwrite an unreserved guest range.
      if(mprotect(v.data_,v.size_,PROT_READ)!=0) {
        fail("fallback source mprotect",&v,errno);return rollback();
      }
      if(mmap(target,v.size_,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0)!=target) {
        fail("fallback anonymous mmap",&v,errno);return rollback();
      }
      memcpy(target,v.data_,v.size_);
      if(mprotect(target,v.size_,prot)!=0) {
        fail("fallback target mprotect",&v,errno);return rollback();
      }
      ++copied;
    }
    if(prot&PROT_EXEC)
      __builtin___clear_cache(static_cast<char*>(target),static_cast<char*>(target)+v.size_);
  }
  for(const auto& v:moved) r.mark_used(r.context,v.addr,v.size);
  clear();
  if(copied) fprintf(stderr,"Duo cache placement: %zu mappings used anonymous copy fallback\n",copied);
  return true;
}

}  // namespace idroid::duo_mapping
