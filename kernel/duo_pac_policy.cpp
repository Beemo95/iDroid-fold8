// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_pac_policy.h"
#include <cerrno>
#include <cstdio>
#include <pthread.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__aarch64__) && defined(__linux__)
#include <sys/auxv.h>
#include <sys/prctl.h>
#if defined(__ANDROID__)
#include <android/api-level.h>
// Available in Bionic's static libc_init_static.cpp; not an NDK public API.
extern "C" void android_set_application_target_sdk_version(int) __attribute__((weak));
#endif
extern "C" uint64_t duo_sign_ia(uint64_t, uint64_t);
extern "C" uint64_t duo_sign_ib(uint64_t, uint64_t);
extern "C" uint64_t duo_sign_da(uint64_t, uint64_t);
extern "C" uint64_t duo_sign_db(uint64_t, uint64_t);
extern "C" uint64_t duo_auth_ia(uint64_t, uint64_t);
extern "C" uint64_t duo_auth_ib(uint64_t, uint64_t);
extern "C" uint64_t duo_auth_da(uint64_t, uint64_t);
extern "C" uint64_t duo_auth_db(uint64_t, uint64_t);
#endif

namespace idroid::duo_pac_policy {
namespace {
Mode guest_mode = Mode::legacy;
Domain guest_domain;
}
static bool capture_detail(Domain& out, bool report) {
#if defined(__aarch64__) && defined(__linux__)
  constexpr unsigned long hwcap_paca = 1ul << 30;
  constexpr int get_enabled_keys = 61, required = 0xf;
  if (!(getauxval(AT_HWCAP) & hwcap_paca)) {
    if (report) fprintf(stderr, "Duo PAC capture: HWCAP_PACA absent\n");
    return false;
  }
  const int keys = prctl(get_enabled_keys, 0ul, 0ul, 0ul, 0ul);
  const int error = errno;
  if (keys < 0 || (keys & required) != required) {
    if (report) fprintf(stderr, "Duo PAC capture: enabled-key mask=%d required=%d errno=%d\n", keys, required, keys < 0 ? error : 0);
    return false;
  }
  using Op = uint64_t (*)(uint64_t, uint64_t);
  const Op sign[] = {duo_sign_ia, duo_sign_ib, duo_sign_da, duo_sign_db};
  const Op auth[] = {duo_auth_ia, duo_auth_ib, duo_auth_da, duo_auth_db};
  Domain candidate;
  for (size_t k = 0; k < 4; ++k) {
    bool changed = false;
    for (size_t i = 0; i < 8; ++i) {
      const uint64_t target = 0x180001000ull + 8*i;
      const uint64_t modifier = 0x5a5a000180002000ull + 16*i;
      const uint64_t signed_value = sign[k](target, modifier);
      if (auth[k](signed_value, modifier) != target) {
        if (report) fprintf(stderr, "Duo PAC capture: round-trip failed (key index %zu)\n", k);
        return false;
      }
      changed |= signed_value != target;
      candidate.signatures[k*8+i] = signed_value;
    }
    if (!changed) {
      if (report) fprintf(stderr, "Duo PAC capture: inactive key index %zu\n", k);
      return false;
    }
  }
  out = candidate;
  return true;
#else
  (void)out;
  (void)report;
  return false;
#endif
}
bool capture(Domain& out) { return capture_detail(out, false); }
bool matches(const Domain& expected) {
  Domain current;
  return capture(current) && current == expected;
}
bool init_guest(const char* machine, const char* board) {
  guest_mode = mode(machine, board);
  if (guest_mode == Mode::legacy) return true;
  if (guest_mode == Mode::native && capture(guest_domain)) return true;
  guest_mode = Mode::invalid;
  return false;
}
bool native_guest() { return guest_mode == Mode::native; }
bool guest_thread_ok() {
  return guest_mode == Mode::legacy || (guest_mode == Mode::native && matches(guest_domain));
}
bool lifecycle_check() {
  Domain domain;
  if (!capture_detail(domain, true)) return false;
  // Run before starting any worker threads; no key changes in parent or child.
  const pid_t child = fork();
  if (child < 0) {
    fprintf(stderr, "Duo PAC lifecycle: fork failed errno=%d\n", errno);
    return false;
  }
  if (!child) _exit(matches(domain) ? 0 : 1);
  int status = 0;
  pid_t got;
  do { got = waitpid(child, &status, 0); } while (got < 0 && errno == EINTR);
  if (got != child || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    fprintf(stderr, "Duo PAC lifecycle: fork domain not proven (wait=%d status=%#x)\n", int(got), status);
    return false;
  }
  fprintf(stderr, "Duo PAC lifecycle: fork domain pass\n");
  struct Check { const Domain* domain; bool ok = false; } check{&domain};
  pthread_t worker;
  if (pthread_create(&worker, nullptr, [](void* arg) -> void* {
        auto& c = *static_cast<Check*>(arg);
        c.ok = matches(*c.domain);
        return nullptr;
      }, &check) != 0) return false;
  // On join failure the stack argument must remain alive. Terminate this diagnostic.
  if (pthread_join(worker, nullptr) != 0) _exit(2);
  const bool parent = matches(domain);
  fprintf(stderr, "Duo PAC lifecycle: thread=%s parent=%s\n", check.ok?"pass":"not proven", parent?"pass":"not proven");
  return check.ok && parent;
}

// Only the dedicated, static-linked experimental ikernel process is affected.
// Never change the APK target SDK, disable PAC keys, or accept a failed probe.
bool prepare_lifecycle() {
  if (lifecycle_check()) return true;
#if defined(__ANDROID__) && defined(__aarch64__)
  const int previous = android_get_application_target_sdk_version();
  if (previous < 31 || !android_set_application_target_sdk_version) {
    fprintf(stderr, "Duo PAC: static Bionic compatibility control unavailable (target=%d)\n", previous);
    return false;
  }
  // Bionic >=31 resets APIA in pthread_start. A guest shared cache needs one
  // domain across guest threads. This changes native libc compatibility policy
  // only for ikernel; it also removes host per-thread IA key diversification.
  android_set_application_target_sdk_version(30);
  fprintf(stderr, "Duo PAC: ikernel-only Bionic target %d -> %d; checking fork/thread again\n",
          previous, android_get_application_target_sdk_version());
  if (android_get_application_target_sdk_version() == 30 && lifecycle_check()) return true;
  android_set_application_target_sdk_version(previous);
#endif
  return false;
}
}
