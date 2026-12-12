// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_pac_policy.h"
#include <cassert>
#include <cstdio>
using namespace idroid::duo_pac_policy;
int main() {
  assert(mode("iPhone14,7", "D27AP") == Mode::legacy);
  assert(mode("Watch7,1", "N187AP") == Mode::legacy);
  assert(mode("iPhone19,4", "V68AP") == Mode::native);
  assert(mode("iPhone19,4", "D27AP") == Mode::invalid);
  assert(mode("iPhone14,7", "V68AP") == Mode::invalid);
  assert(mode(nullptr, "V68AP") == Mode::invalid);
  Domain a, b;
  assert(a == b);
  b.signatures[31] = 1;
  assert(!(a == b));
  assert(init_guest("iPhone14,7", "D27AP") && !native_guest() && guest_thread_ok());
  assert(!init_guest("iPhone19,4", "D27AP") && !guest_thread_ok());
#if !defined(__aarch64__) || !defined(__linux__)
  const Domain before = b;
  assert(!capture(b) && b == before && !matches(b));
  assert(!init_guest("iPhone19,4", "V68AP") && !native_guest() && !guest_thread_ok());
  assert(!lifecycle_check());
  std::puts("duo_pac_policy_test PASS (non-ARM rejection; native lifecycle NOT RUN)");
#else
  std::puts("duo_pac_policy_test PASS (policy only; use lifecycle diagnostic for native keys)");
#endif
}
