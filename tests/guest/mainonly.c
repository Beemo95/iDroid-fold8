// SPDX-License-Identifier: GPL-3.0-or-later
// Standard C runtime only. Deliberately no application constructor.
#include <unistd.h>

int main(void) {
  static const char mark[] = "startup:bare_main\n";
  return write(1, mark, sizeof mark - 1) == sizeof mark - 1 ? 0 : 34;
}
