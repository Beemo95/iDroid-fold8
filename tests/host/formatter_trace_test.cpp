// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/formatter_trace.h"
#include <cassert>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

using namespace idroid::formatter_trace;
using namespace idroid::gen;

struct Result { int err; uint64_t v0; };

int main() {
  assert(enabled(true, "/System/Library/Filesystems/apfs.fs/newfs_apfs"));
  assert(!enabled(false, "/sbin/newfs_apfs"));
  assert(!enabled(true, "/sbin/launchd"));
  assert(!enabled(true, "/tmp/newfs_apfs"));
  for (auto n : {B_write,B_write_nocancel,B_writev,B_writev_nocancel,
                 B_pwrite,B_pwrite_nocancel,B_pwritev,B_pwritev_nocancel,
                 B_guarded_write_np,B_guarded_pwrite_np,B_guarded_writev_np})
    assert(operation(n, nullptr) == Stage::write);
  assert(operation(B_read, nullptr) == Stage::none);
  uint64_t args[2]{0, 0x40046418u};
  assert(operation(B_ioctl, args) == Stage::block_size);
  args[1] = 0x4004644d;
  assert(operation(B_ioctl, args) == Stage::physical_size);
  args[1] = 0x40086419;
  assert(operation(B_ioctl, args) == Stage::count);
  args[1] = 0x20006416;
  assert(operation(B_ioctl, args) == Stage::other_disk);
  args[1] = 0x4004667a;
  assert(operation(B_ioctl, args) == Stage::none);

  Trace trace;
  assert(trace.first(Stage::open) && !trace.first(Stage::open));
  int calls = 0, events = 0;
  bool target = false;
  auto predicate = [&] { errno = ENOENT; return target; };
  auto report = [&](bool returned, int err, uint64_t result) {
    assert(returned == ((events % 2) != 0));
    ++events;
    if (returned) assert(err == 0 && result == 1);
    errno = EPIPE;
  };
  FILE* tmp = tmpfile();
  assert(tmp);
  auto io = [&] {
    ++calls;
    assert(errno == EAGAIN);
    auto n = pwrite(fileno(tmp), "x", 1, 0);
    assert(n == 1);
    errno = EINTR;
    return Result{0, uint64_t(n)};
  };
  for (int i = 0; i < 100; ++i) {
    target = i != 0;
    errno = EAGAIN;
    auto r = trace.run(Stage::write, predicate, io, report);
    assert(errno == EINTR && r.err == 0 && r.v0 == 1);
    assert(events == (i == 0 ? 0 : 2));
  }
  assert(calls == 100);
  fclose(tmp);

  Trace failed;
  int failures = 0;
  auto r = failed.run(Stage::write, predicate, [] {
    assert(write(-1, "x", 1) == -1);
    return Result{errno, 0};
  }, [&](bool returned, int err, uint64_t result) {
    ++failures;
    if (returned) assert(err == EBADF && result == 0);
    errno = EPIPE;
  });
  assert(errno == EBADF && r.err == EBADF && failures == 2);
  assert(failed.first(Stage::count) && !failed.first(Stage::count));
  std::puts("formatter_trace_test PASS");
}
