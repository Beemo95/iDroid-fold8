// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_mapping.h"
#include <cstdlib>
#include <sys/mman.h>
#include <unistd.h>

namespace idroid::duo_mapping {

bool Set::install_reserved(const Reservation& r) {
  const long host_page = sysconf(_SC_PAGESIZE);
  if (host_page <= 0 || r.begin >= r.end || !r.is_free || !r.mark_used || views_.empty())
    return false;
  const auto page = static_cast<uint64_t>(host_page);
  if (r.begin % page || r.end % page) return false;
  uint64_t previous = r.begin;
  for (const auto& v : views_) {
    const uint64_t source = reinterpret_cast<uintptr_t>(v.data_);
    if (!v.data_ || !v.size_ || v.address_ < previous || v.address_ >= r.end ||
        v.size_ > r.end - v.address_ || v.address_ % page || v.size_ % page ||
        (v.init_prot_ & ~7u) || (v.init_prot_ & 6u) == 6u ||
        source > UINT64_MAX - v.size_ ||
        (source < r.end && r.begin < source + v.size_) ||
        !r.is_free(r.context, v.address_, v.size_)) return false;
    previous = v.address_ + v.size_;
  }
  // The caller owns the entire PROT_NONE reservation. MAP_FIXED is used only
  // to replace that reservation; no other thread can claim pages in this phase.
  struct Range { uint64_t addr; size_t size; };
  std::vector<Range> moved;
  moved.reserve(views_.size());
  auto rollback = [&]() {
    for (const auto& v : moved) {
      void* addr = reinterpret_cast<void*>(v.addr);
      // A failed restoration is fatal: the allocator cannot safely represent
      // a missing reservation. No allocator marks have been published yet.
      if (mmap(addr, v.size, PROT_NONE,
               MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) != addr)
        std::abort();
    }
    clear();
    return false;
  };
  for (auto& v : views_) {
    int prot = 0;
    if (v.init_prot_ & 1) prot |= PROT_READ;
    if (v.init_prot_ & 2) prot |= PROT_WRITE;
    if (v.init_prot_ & 4) prot |= PROT_EXEC;
    if (mprotect(v.data_, v.size_, prot) != 0) return rollback();
    void* target = reinterpret_cast<void*>(v.address_);
    void* result = mremap(v.data_, v.size_, v.size_, MREMAP_MAYMOVE | MREMAP_FIXED, target);
    if (result == MAP_FAILED) {
      // MREMAP_FIXED may have removed the destination before failing.
      moved.push_back({v.address_, v.size_});
      return rollback();
    }
    if (result != target) std::abort();
    if (prot & PROT_EXEC)
      __builtin___clear_cache(static_cast<char*>(target), static_cast<char*>(target) + v.size_);
    moved.push_back({v.address_, v.size_});
    // Ownership transfers to the VM; the staging destructor must not unmap it.
    v.data_ = nullptr;
  }
  for (const auto& v : moved) r.mark_used(r.context, v.addr, v.size);
  clear();
  return true;
}

}  // namespace idroid::duo_mapping
