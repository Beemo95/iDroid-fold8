// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "darwin.h"
#include "formatter_trace.h"
#include "log.h"
#include <cstring>

namespace idroid::formatter_open {

// One attempt per exact absolute alias. An enabled line alone means no matching
// request observed, not that the formatter reached main or that logs are complete.
struct Watch {
  bool enabled = false;
  std::atomic<unsigned> seen{0};

  static void emit(const char* stage, const char* alias, int err) {
    const int saved = errno;
    const char* result;
    switch (err) {
      case 0: result = "ok"; break;
      case darwin::ENOENT_: case darwin::ENXIO_: result = "missing"; break;
      case darwin::EACCES_: case darwin::EPERM_: case darwin::EROFS_: result = "denied"; break;
      case darwin::ELOOP_: case darwin::ENAMETOOLONG_: case darwin::ENOTDIR_: result = "path"; break;
      case darwin::ENOSPC_: case darwin::EMFILE_: case darwin::ENOMEM_: result = "resource"; break;
      case darwin::EIO_: result = "io"; break;
      default: result = "other";
    }
    logf("duo-format-open %s %s %s", stage, alias, result);
    errno = saved;
  }

  void init(const char* flag, bool duo, const char* exe) {
    enabled = flag && !strcmp(flag, "1") && formatter_trace::enabled(duo, exe);
    if (enabled) emit("enabled", "target", 0);
  }

  static unsigned target(const char* path) {
    if (!path) return 0;
    if (!strcmp(path, "/dev/disk0s1")) return 1;
    if (!strcmp(path, "/dev/rdisk0s1")) return 2;
    return 0;
  }

  static const char* alias(unsigned kind) {
    return kind == 1 ? "block" : kind == 2 ? "raw" : "other";
  }

  unsigned request(const char* exe, const char* path) {
    if (!enabled || !formatter_trace::enabled(true, exe)) return 0;
    unsigned kind = target(path);
    if (!kind || (seen.fetch_or(kind, std::memory_order_relaxed) & kind)) return 0;
    emit("request", alias(kind), 0);
    return kind;
  }

  template<class Resolve, class Open, class Fail>
  auto run(const char* exe, const char* path, char* resolved, Resolve resolve, Open open, Fail fail) {
    const unsigned kind = request(exe, path);
    const int err = resolve();
    const unsigned dest = kind && !err ? target(resolved) : kind;
    if (kind) emit("resolve", alias(dest), err);
    if (err) return fail(err);
    auto result = open();
    if (kind) emit("return", alias(dest), result.err);
    return result;
  }
};
inline Watch watch;
}  // namespace idroid::formatter_open
