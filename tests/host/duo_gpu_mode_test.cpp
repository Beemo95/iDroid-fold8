// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_gpu_mode.h"
#include <cassert>
#include <cstdio>
using idroid::duo_gpu_mode::allowed;
int main() {
  unsigned accepted = 0;
  for (unsigned i = 0; i < 128; ++i) {
    const bool ok = allowed(i&1, i&2, i&4, i&8, i&16, i&32, i&64);
    // CPU: neither mode, host, nor record. Apps: all three exclusions.
    // Compositor: only camera excluded.
    assert(ok == ((i&15)==0 || i==117 || i==70));
    accepted += ok;
  }
  assert(accepted == 10);
  puts("duo_gpu_mode_test PASS");
}
