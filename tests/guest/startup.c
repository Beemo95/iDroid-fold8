// SPDX-License-Identifier: GPL-3.0-or-later
// No Foundation calls, device access or firmware-specific dependencies.
#include <unistd.h>

static volatile int initialized;

__attribute__((constructor)) static void early(void) {
  static const char mark[] = "startup:constructor\n";
  if (initialized || write(1, mark, sizeof mark - 1) != sizeof mark - 1) _exit(31);
  initialized = 1;
}

int main(void) {
  static const char mark[] = "startup:main\ndone\n";
  if (initialized != 1) return 32;
  return write(1, mark, sizeof mark - 1) == sizeof mark - 1 ? 0 : 33;
}
