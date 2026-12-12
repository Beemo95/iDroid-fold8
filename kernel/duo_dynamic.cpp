// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_dynamic.h"
#include <cstdlib>
#include <sys/mman.h>
#include <unistd.h>

namespace idroid::duo_dynamic {
bool place(uint64_t addr, uint64_t size, const Bytes& bytes) {
  const long p = sysconf(_SC_PAGESIZE);
  if (p <= 0 || !addr || size < bytes.size() || size > (16u << 20) ||
      addr % p || size % p || addr > UINTPTR_MAX || size > UINTPTR_MAX-addr)
    return false;
  auto* target = reinterpret_cast<void*>(addr);
  auto rollback = [&]() {
    if (mmap(target, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS |
             MAP_FIXED | MAP_NORESERVE, -1, 0) != target) std::abort();
    return false;
  };
  if (mprotect(target, size, PROT_READ | PROT_WRITE) != 0) return rollback();
  memset(target, 0, size);
  memcpy(target, bytes.data(), bytes.size());
  if (mprotect(target, size, PROT_READ) != 0) return rollback();
  return true;
}
}
