// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/bsd_disk.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/ioctl.h>
static_assert(FIODTYPE == idroid::bsd_disk::kFiodtype);
#endif

using namespace idroid;
static std::string root;
static int32_t value;
static int writes;

static bool lookup(const char* name, bool* raw, uint32_t* dev) {
  *raw = false;
  if (std::strcmp(name, "disk0s1") != 0) return false;
  *dev = 123;
  return true;
}

static bool is_disk(int fd) {
  char name[4096];
#ifdef __APPLE__
  if (fcntl(fd, F_GETPATH, name) < 0) return false;
#else
  auto path = "/proc/self/fd/" + std::to_string(fd);
  const auto n = readlink(path.c_str(), name, sizeof name - 1);
  if (n <= 0) return false;
  name[n] = 0;
#endif
  return bsd_disk::registered_image(name, root, lookup, nullptr);
}

static bool copy(uint64_t address, const void* src, size_t size) {
  if (address != 42) return false;
  assert(size == sizeof value);
  std::memcpy(&value, src, size);
  ++writes;
  return true;
}

int main() {
  char temp[] = "/tmp/idroid-fdtype-XXXXXX";
  assert(mkdtemp(temp));
  char canonical[4096];
  assert(realpath(temp, canonical));
  root = std::string(canonical) + "/root";
  const auto disks = std::string(canonical) + "/disks";
  assert(mkdir(disks.c_str(), 0700) == 0);
  const auto image = disks + "/disk0s1";
  const auto marker = disks + "/duo-format-ready";
  uint32_t dev = 0;
  assert(bsd_disk::registered_image(image.c_str(), root, lookup, &dev) && dev == 123);
  for (const auto* suffix : {"/disks/disk1", "/disks/rdisk0s1", "/disks/nested/disk0s1",
                             "/disks/disk0s1.bak", "/disks2/disk0s1", "/disks/duo-format-ready"})
    assert(!bsd_disk::registered_image((std::string(canonical)+suffix).c_str(), root, lookup, &dev));
  assert(bsd_disk::format_target("/dev/disk0s1"));
  assert(bsd_disk::format_target("/dev/rdisk0s1"));
  for (auto path : {"/dev/disk0s1s1", "/dev/disk0s10", "/dev/rdisk0s1.tmp", "/tmp/disk0s1"})
    assert(!bsd_disk::format_target(path));
  const int missing = open(image.c_str(), O_RDONLY);
  const int saved = errno;
  assert(missing == -1 && saved == ENOENT);
  // Simulate an unavailable log descriptor between open and result delivery.
  assert(write(-1, "x", 1) < 0 && errno == EBADF);
  assert(bsd_disk::open_error(missing, saved) == ENXIO);
  assert(bsd_disk::open_error(-1, EACCES) == EACCES);
  assert(bsd_disk::open_error(0, EBADF) == 0);
  const int fd = open(image.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
  assert(fd >= 0);
  const int alias = dup(fd);
  assert(alias >= 0);
  auto query = [](int f, uint64_t out) { return bsd_disk::fiodtype(f, out, is_disk(f), copy); };
  assert(query(fd, 42) == 0 && value == 2 && writes == 1);
  assert(query(fd, 0) == darwin::EFAULT_ && writes == 1);
  assert(close(fd) == 0);
  assert(query(fd, 42) == darwin::EBADF_);
  const int other = open(marker.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
  assert(other >= 0 && dup2(other, fd) == fd);
  assert(query(fd, 42) == darwin::ENOTTY_ && writes == 1);
  assert(query(alias, 42) == 0 && value == 2 && writes == 2);
  if (other != fd) assert(close(other) == 0);
  assert(close(fd) == 0 && close(alias) == 0);
  assert(unlink(marker.c_str()) == 0 && unlink(image.c_str()) == 0);
  assert(rmdir(disks.c_str()) == 0 && rmdir(canonical) == 0);
  std::puts("bsd_disk_test PASS");
}
