// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <fcntl.h>
#include <string_view>

#include "darwin.h"

namespace idroid::bsd_disk {

// Only identify the formatter's intended endpoints. Never print arbitrary paths.
inline bool format_target(std::string_view path) {
  return path == "/dev/disk0s1" || path == "/dev/rdisk0s1";
}

// A failed diagnostic write must not replace the underlying open(2) errno.
inline int open_error(int fd, int saved_errno) {
  if (fd >= 0) return 0;
  return saved_errno == ENOENT ? ENXIO : saved_errno;
}

// Both block and raw opens resolve to the same backing file. A sibling such
// as the formatter's ready marker is not itself a device.
inline bool registered_image(const char* host, std::string_view root,
                             bool (*lookup)(const char*, bool*, uint32_t*), uint32_t* rdev) {
  if (!host || !root.starts_with('/')) return false;
  std::string_view name(host);
  const auto parent = root.substr(0, root.rfind('/') + 1);
  if (!name.starts_with(parent)) return false;
  name.remove_prefix(parent.size());
  constexpr std::string_view dir = "disks/";
  if (!name.starts_with(dir)) return false;
  name.remove_prefix(dir.size());
  if (!name.starts_with("disk") || name.find('/') != name.npos) return false;
  bool raw = false;
  uint32_t dev = 0;
  if (!lookup(name.data(), &raw, &dev) || raw) return false;
  if (rdev) *rdev = dev;
  return true;
}

// Darwin sys/filio.h FIODTYPE: return the device switch class (sys/conf.h),
// not a directory entry type or the backing file's Linux mode.
inline constexpr uint32_t kFiodtype = 0x4004667au;
inline int fiodtype(int fd, uint64_t out, bool disk_fd,
                    bool (*copy)(uint64_t, const void*, size_t)) {
  if (!disk_fd)
    return fcntl(fd, F_GETFD) < 0 && errno == EBADF ? darwin::EBADF_ : darwin::ENOTTY_;
  constexpr int32_t disk = 2;  // D_DISK
  return copy(out, &disk, sizeof disk) ? 0 : darwin::EFAULT_;
}

}  // namespace idroid::bsd_disk
