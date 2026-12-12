// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_mapping.h"
#include "duo_entry.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace idroid::duo_mapping {

void View::clear() {
  if (data_) munmap(data_, size_);
  data_ = nullptr;
  size_ = 0;
  address_ = 0;
  init_prot_ = 0;
}
View::~View() { clear(); }
View::View(View&& other) noexcept { *this = std::move(other); }
View& View::operator=(View&& other) noexcept {
  if (this != &other) {
    clear();
    data_ = std::exchange(other.data_, nullptr);
    size_ = std::exchange(other.size_, 0);
    address_ = std::exchange(other.address_, 0);
    init_prot_ = std::exchange(other.init_prot_, 0);
  }
  return *this;
}

static bool valid(const Spec& s, uint64_t base, uint64_t end, uint64_t page) {
  constexpr uint64_t max_slide = 4u << 20;
  const int flags = fcntl(s.fd, F_GETFL);
  struct stat st{};
  if (flags < 0 || (flags & O_ACCMODE) != O_RDONLY || fstat(s.fd, &st) != 0 ||
      !S_ISREG(st.st_mode) || st.st_size < 0) return false;
  const auto length = static_cast<uint64_t>(st.st_size);
  if (!s.size || s.address < base || s.address >= end || s.size > end-s.address ||
      s.address % page || s.file_offset % page || s.size % page ||
      s.size > std::numeric_limits<size_t>::max() ||
      s.file_offset > length || s.size > length-s.file_offset ||
      (s.init_prot & ~7u) || (s.init_prot & 6u) == 6u) return false;
  if (!s.slide_size) return s.slide_offset == 0;
  return s.slide_size >= 24 && s.slide_size <= max_slide &&
         s.slide_offset <= length && s.slide_size <= length-s.slide_offset;
}

static bool read_exact(int fd, uint8_t* buf, size_t size, uint64_t off) {
  while (size) {
    const auto n = pread(fd, buf, size, static_cast<off_t>(off));
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    buf += n;
    off += static_cast<uint64_t>(n);
    size -= static_cast<size_t>(n);
  }
  return true;
}

bool Set::prepare(const std::vector<Spec>& specs, uint64_t base, uint64_t end,
                  duo_fixups::Sign signer, void* context, std::string* error, uint64_t plain_target_end) {
  if(error)error->clear();
  auto fail=[&](const char* why,const Spec* s=nullptr,int err=0) {
    if(error) {
      char detail[320];
      if(s)snprintf(detail,sizeof detail,"%s: addr=%#llx size=%#llx fileOff=%#llx slideOff=%#llx slideSize=%#llx prot=%u errno=%d (%s)",why,
                    (unsigned long long)s->address,(unsigned long long)s->size,(unsigned long long)s->file_offset,
                    (unsigned long long)s->slide_offset,(unsigned long long)s->slide_size,s->init_prot,err,err?strerror(err):"none");
      else snprintf(detail,sizeof detail,"%s",why);
      *error=detail;
    }
    return false;
  };
  const long p = sysconf(_SC_PAGESIZE);
  if (p <= 0 || base >= end || end > (uint64_t{1} << 56) ||
      (plain_target_end && (plain_target_end<end || plain_target_end>(uint64_t{1}<<56))) ||
      specs.empty() || specs.size() > 4096) return fail("invalid staging batch");
  // Validate every range before creating a single mapping.
  auto sorted = specs;
  std::sort(sorted.begin(), sorted.end(), [](const Spec& a, const Spec& b) {
    return a.address < b.address;
  });
  uint64_t previous = base;
  for (const auto& s : sorted) {
    if (!valid(s,base,end,static_cast<uint64_t>(p))) return fail("invalid mapping metadata",&s);
    if (s.address < previous) return fail("overlapping mapping",&s);
    previous = s.address + s.size;
  }
  std::vector<View> candidate;
  candidate.reserve(sorted.size());
  size_t external_plain=0;
  for (const auto& s : sorted) {
    View v;
    const auto size = static_cast<size_t>(s.size);
    const int prot = PROT_READ | (s.slide_size ? PROT_WRITE : 0);
    void* mem = mmap(nullptr, size, prot, MAP_PRIVATE, s.fd, static_cast<off_t>(s.file_offset));
    if (mem == MAP_FAILED) return fail("mmap",&s,errno);
    if (mem == nullptr) { munmap(mem,size); return fail("mmap returned null",&s); }
    v.data_ = static_cast<uint8_t*>(mem);
    v.address_ = s.address;
    v.size_ = size;
    v.init_prot_ = s.init_prot;
    if (s.slide_size) {
      std::vector<uint8_t> slide(static_cast<size_t>(s.slide_size));
      if (!read_exact(s.fd,slide.data(),slide.size(),s.slide_offset)) return fail("read slide info",&s,errno);
      duo_fixups::Error detail;
      if (!duo_fixups::relocate_mapping(v.data_,size,slide.data(),slide.size(),
                                        s.address,base,end,signer,context,&detail,plain_target_end,&external_plain)) {
        fail(detail.reason?detail.reason:"slide relocation",&s);
        if(error) {
          char extra[192];
          snprintf(extra,sizeof extra," fixupVA=%#llx raw=%#llx valueAdd=%#llx base=%#llx end=%#llx",
                   (unsigned long long)detail.address,(unsigned long long)detail.raw,
                   (unsigned long long)detail.value_add,(unsigned long long)base,(unsigned long long)end);
          *error+=extra;
        }
        return false;
      }
      if (mprotect(v.data_,size,PROT_READ)!=0) return fail("mprotect read-only",&s,errno);
    }
    candidate.push_back(std::move(v));
  }
  views_.swap(candidate);
  if(external_plain) fprintf(stderr,"Duo slide v5: %zu ordinary rebase values outside cache; no extra mappings installed\n",external_plain);
  return true;
}

bool Set::rewrite_tls(const std::vector<duo_cache_text::Range>& ranges, size_t& hits) {
  // Validate every range before changing protections. Ranges are sorted and
  // cannot cross mappings, overlap, or include a non-executable view.
  size_t index=0;
  uint64_t end=0;
  for (const auto& r:ranges) {
    if (!r.size || r.addr%4 || r.size%4 || r.addr<end || r.addr>UINT64_MAX-r.size) return false;
    end=r.addr+r.size;
    while(index<views_.size() && r.addr>=views_[index].address_+views_[index].size_) ++index;
    if(index==views_.size()) return false;
    const auto& v=views_[index];
    if(!(v.init_prot_&4) || r.addr<v.address_ || end>v.address_+v.size_) return false;
  }
  size_t total=0;
  index=0;
  for (auto& v:views_) {
    bool writable=false;
    while(index<ranges.size() && ranges[index].addr<v.address_+v.size_) {
      const auto& r=ranges[index++];
      auto* p=v.data_+(r.addr-v.address_);
      // Avoid dirtying code pages that do not contain TLS reads.
      for(size_t i=0;i<r.size;i+=4) {
        uint32_t old;
        memcpy(&old,p+i,4);
        uint32_t next=duo_pauth_lr::rewrite_word(duo_entry::tls_word(old));
        if(next==old) continue;
        if(!writable) {
          if(mprotect(v.data_,v.size_,PROT_READ|PROT_WRITE)) return false;
          writable=true;
        }
        memcpy(p+i,&next,4);
        ++total;
      }
    }
    if(writable && mprotect(v.data_,v.size_,PROT_READ)) return false;
  }
  hits=total;
  return true;
}

}  // namespace idroid::duo_mapping
