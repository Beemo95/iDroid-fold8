// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace idroid::duo_pac_policy {
enum class Mode { legacy, native, invalid };
inline Mode mode(const char* machine, const char* board) {
  const bool model = machine && std::strcmp(machine, "iPhone19,4") == 0;
  const bool device = board && std::strcmp(board, "V68AP") == 0;
  if (model != device) return Mode::invalid;
  return model ? Mode::native : Mode::legacy;
}

// Compare signatures of fixed diagnostic inputs, not the secret PAC keys.
// Never serialize or log the signatures; they are valid only in this key domain.
struct Domain {
  std::array<uint64_t, 32> signatures{};
  bool operator==(const Domain&) const = default;
};

// Does not change key enablement or reset keys. Output is unchanged on failure.
bool capture(Domain& out);
bool matches(const Domain& expected);
// Called once before guest threads or guest cache mappings exist.
bool init_guest(const char* machine, const char* board);
bool native_guest();
bool guest_thread_ok();
// Standalone diagnostic before guest initialization; checks real fork and pthread.
bool lifecycle_check();
// Experimental Duo-only process-local Bionic compatibility, with mandatory re-probe.
bool prepare_lifecycle();
}
