// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_runtime.h"
#include "duo_dynamic.h"
#include "duo_loader.h"
#include "duo_pac.h"
#include "identity.h"
#include "path.h"
#include "trap.h"
#include "vm.h"
#include <cstring>
#include <cstdio>
#include <sys/stat.h>

namespace idroid::duo_runtime {
bool prepare(loader::SharedCache& cache, std::string& error) {
  auto fail = [&](const char* message) { error = message; return false; };
  const auto& id = identity::get();
  if (strcmp(id.machine, "iPhone19,4") || strcmp(id.board, "V68AP") ||
      strcmp(id.os_build, "24B91034") || strcmp(id.os_version, "27.2.1"))
    return fail("root is not the pinned V68AP firmware");
  if (!duo_pac::available()) return fail("native IA/DA PAC not proven");
  char dir[path::kMax], file[path::kMax];
  if (path::resolve(duo_dynamic::kDirectory, true, dir) ||
      path::resolve(duo_dynamic::kCache, true, file))
    return fail("cannot resolve the pinned x1 cache path");
  duo_mapping::Set staged;
  duo_loader::Info info;
  if (!duo_loader::prepare(dir, staged, info, duo_pac::sign, nullptr, error, true)) return false;
  struct stat st{};
  if (stat(file, &st) || !S_ISREG(st.st_mode) ||
      static_cast<uint64_t>(st.st_dev) != info.host_dev ||
      static_cast<uint64_t>(st.st_ino) != info.inode)
    return fail("main cache file identity changed or mismatched");
  const int32_t guest_dev = trap::volume_dev(file);
  if (guest_dev == -1) return fail("main cache is not on a guest volume");
  if (!info.dynamic_size || info.dynamic_size > (16u << 20) ||
      !vm::range_in_guest(info.dynamic_address, info.dynamic_size) ||
      !vm::is_free(info.dynamic_address, info.dynamic_size))
    return fail("invalid or unavailable dynamic region");
  std::string placement_error;
  if (!duo_loader::install_in_reserved_guest(staged,&placement_error)) {
    error="cannot place x1 cache: "+placement_error;
    return false;
  }
  if (!vm::is_free(info.dynamic_address, info.dynamic_size) ||
      !duo_dynamic::place(info.dynamic_address, info.dynamic_size,
                          duo_dynamic::encode(static_cast<uint32_t>(guest_dev), info.inode)))
    return fail("cannot construct dynamic region");
  vm::mark(info.dynamic_address, info.dynamic_size, true);
  loader::SharedCache next{};
  next.base = info.base;
  next.size = info.end - info.base;
  next.dyld_mh = info.mh;
  next.dyld_entry = info.entry;
  next.dynamic_offset = info.dynamic_address - info.base;
  next.dynamic_size = info.dynamic_size;
  next.dev = static_cast<uint32_t>(guest_dev);
  next.ino = info.inode;
  memcpy(next.uuid, info.uuid, sizeof next.uuid);
  loader::register_file(next.dev, next.ino, duo_dynamic::kCache);
  cache = next;
  printf("Duo cache TLS reads rewritten: %zu\n", info.tls_words);
  error.clear();
  return true;
}
}
