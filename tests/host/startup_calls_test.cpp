// SPDX-License-Identifier: GPL-3.0-or-later
#include "startup_calls.h"
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace idroid {
char g_exe_path[1024]{};
std::vector<std::string> records;
void logf(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  char line[96];
  vsnprintf(line, sizeof line, fmt, ap);
  va_end(ap);
  records.emplace_back(line);
  errno = EIO;
}
}

int main() {
  using namespace idroid;
  using namespace startup_calls;
  static_assert(bsd_kind(gen::B_bsdthread_register) == registration);
  static_assert(mach_kind(gen::M_mach_msg2_trap) == message);
  static_assert(bsd_kind(-1) == skip && mach_kind(1000000) == skip);
  static_assert(!allowed("/idroid-smoke/startup-extra"));
  const int leader = getpid();
  { Scope s(file, leader); }
  strcpy(g_exe_path, "/idroid-smoke/startup");
  { Scope s(file, leader + 1); }
  { Scope s(skip, leader); }
  { Scope s(count, leader); }
  assert(records.empty());
  { Scope s(registration, leader); assert(records.size() == 1); }
  assert(records[0] == "startup-call registration entered");
  assert(records[1] == "startup-call registration completed");
  strcpy(g_exe_path, "/idroid-smoke/mainonly");
  for (unsigned i = 0; i < 1024; ++i) {
    errno = EAGAIN;
    { Scope s(message, leader); assert(errno == EAGAIN); errno = ENOENT; }
    assert(errno == ENOENT);
  }
  assert(entries[message] == limit + 1);
  assert(records.size() == 2 + 2 * limit + 1);
  assert(records.back() == "startup-call message capped");
  for (const auto& r : records) assert(r.find("main") == std::string::npos);
}
