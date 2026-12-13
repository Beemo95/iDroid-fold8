// SPDX-License-Identifier: GPL-3.0-or-later
// Opt-in test build only. No arguments, payloads, thread IDs or result values.
// 'completed' means handler returned, not success or application entry.
#pragma once
#ifndef IDROID_STARTUP_CALLS
#error startup_calls.h is for the isolated test build only
#endif
#include <atomic>
#include <cerrno>
#include <string_view>
#include <unistd.h>
#include "../../kernel/gen/trap_names.inc"
#include "../../kernel/log.h"

namespace idroid {
extern char g_exe_path[1024];
namespace startup_calls {
enum Kind : unsigned { skip, file, registration, mutex, condition, event, message, semaphore, timer, count };
inline constexpr const char* names[count] = {
    "", "file", "registration", "mutex", "condition", "event", "message", "semaphore", "timer"};

constexpr Kind bsd_kind(int n) {
  using namespace gen;
  switch (n) {
    case B_open: case B_openat: case B_open_nocancel: case B_openat_nocancel:
    case B_fstat64: case B_read: case B_close: case B_write: case B_write_nocancel: return file;
    case B_bsdthread_register: return registration;
    case B_psynch_mutexwait: case B_ulock_wait: case B_ulock_wait2: return mutex;
    case B_psynch_cvwait: return condition;
    case B_kevent: case B_kevent64: case B_kevent_qos: case B_kevent_id: return event;
    default: return skip;
  }
}

constexpr Kind mach_kind(int n) {
  using namespace gen;
  switch (n) {
    case M_mach_msg_trap: case M_mach_msg_overwrite_trap: case M_mach_msg2_trap: return message;
    case M_semaphore_wait_trap: case M_semaphore_wait_signal_trap:
    case M_semaphore_timedwait_trap: case M_semaphore_timedwait_signal_trap: return semaphore;
    case M_mach_wait_until_trap: return timer;
    default: return skip;
  }
}

constexpr bool allowed(std::string_view program) {
  return program == "/idroid-smoke/startup" || program == "/idroid-smoke/mainonly";
}

// At most 16 pairs and one saturation notice per kind per process.
inline constexpr unsigned limit = 16;
static_assert(std::atomic<unsigned>::is_always_lock_free);
inline std::atomic<unsigned> entries[count]{};

inline void emit(Kind k, const char* phase) {
  const int saved = errno;
  logf("startup-call %s %s", names[k], phase);
  errno = saved;
}

class Scope {
  Kind kind = skip;
 public:
  Scope(Kind k, int tid) {
    if (k == skip || k >= count || tid <= 0 || tid != getpid() || !allowed(g_exe_path)) return;
    auto& counter = entries[k];
    unsigned n = counter.load(std::memory_order_relaxed);
    while (n <= limit) {
      if (!counter.compare_exchange_weak(n, n + 1, std::memory_order_relaxed)) continue;
      if (n == limit) emit(k, "capped");
      else {
        kind = k;
        emit(k, "entered");
      }
      return;
    }
  }
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;
  ~Scope() { if (kind != skip) emit(kind, "completed"); }
};
}  // namespace startup_calls
}  // namespace idroid
