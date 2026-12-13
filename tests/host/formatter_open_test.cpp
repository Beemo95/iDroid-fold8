// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic outcomes only. No filesystem or guest interaction.
#include "../../kernel/formatter_open.h"
#include <cassert>
#include <cstdio>
#include <string>

namespace idroid {
std::string log_lines;
void logf(const char* fmt, ...) {
  char text[100];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(text, sizeof text, fmt, ap);
  va_end(ap);
  log_lines += std::string(text) + "\n";
  errno = EIO; // ensure even an unavailable logger does not change results
}
}

using namespace idroid;
using formatter_open::Watch;
constexpr char exe[] = "/sbin/newfs_apfs";
constexpr char block[] = "/dev/disk0s1";
constexpr char raw[] = "/dev/rdisk0s1";
const std::string enabled_line = "duo-format-open enabled target ok\n";
const std::string request_line = "duo-format-open request block ok\n";

struct Result { int err; int value; };
void attempt(Watch& w, const char* name, int resolve_err, int open_err, const char* dest = block,
             const char* program = exe) {
  char out[80];
  int resolves = 0, calls = 0;
  errno = EAGAIN;
  auto result = w.run(program, name, out, [&] {
      assert(errno == EAGAIN);
      ++resolves;
      if (!resolve_err) snprintf(out, sizeof out, "%s", dest);
      errno = EINTR;
      return resolve_err;
    }, [&] {
      assert(errno == EINTR);
      ++calls;
      errno = EBUSY;
      return Result{open_err, open_err ? -1 : 9};
    }, [](int err) { return Result{err, -1}; });
  assert(resolves == 1 && calls == !resolve_err);
  assert(result.err == (resolve_err ? resolve_err : open_err));
  assert(result.value == (result.err ? -1 : 9));
  assert(errno == (resolve_err ? EINTR : EBUSY));
}

int main() {
  for (const char* flag : {"", "0", "yes", "11"}) {
    Watch off;
    off.init(flag, true, exe);
    attempt(off, block, 0, 0);
  }
  Watch off;
  off.init(nullptr, true, exe);
  attempt(off, block, 0, 0);
  off.init("1", false, exe);
  attempt(off, block, 0, 0);
  off.init("1", true, "/other");
  attempt(off, block, 0, 0);
  assert(log_lines.empty());

  Watch active;
  active.init("1", true, exe);
  attempt(active, "/unrelated", 0, 0);
  attempt(active, "/dev/disk0s10", 0, 0);
  attempt(active, block, 0, 0, block, "/other");
  assert(log_lines == enabled_line);
  attempt(active, block, darwin::ELOOP_, 0);
  assert(log_lines == enabled_line + request_line + "duo-format-open resolve block path\n");
  log_lines.clear();
  for (int i = 0; i < 1000; ++i) attempt(active, block, 0, 0);
  assert(log_lines.empty());
  attempt(active, raw, 0, darwin::ENXIO_);
  assert(log_lines == "duo-format-open request raw ok\nduo-format-open resolve block ok\n"
                      "duo-format-open return block missing\n");
  log_lines.clear();
  Watch success;
  success.init("1", true, "/System/Library/Filesystems/apfs.fs/newfs_apfs");
  attempt(success, block, 0, 0);
  assert(log_lines == enabled_line + request_line + "duo-format-open resolve block ok\n"
                      "duo-format-open return block ok\n");
  log_lines.clear();
  attempt(success, raw, 0, darwin::EACCES_, "/unrelated");
  assert(log_lines == "duo-format-open request raw ok\nduo-format-open resolve other ok\n"
                      "duo-format-open return other denied\n");
  puts("formatter_open_test PASS: off, no target, resolution failure, open failure, success, bounded");
}
