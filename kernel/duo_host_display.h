// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace idroid::duo_host_display {
inline constexpr uint32_t kMagic = 0x44464449; // IDFD
enum Candidate : uint32_t { unknown = 0, cover = 1, inner = 2 };

struct State {
  uint32_t display_id = 0, short_side = 0, long_side = 0;
  Candidate candidate = unknown;
  bool valid = false;

  bool same(const State& o) const {
    return valid == o.valid && display_id == o.display_id && short_side == o.short_side &&
           long_side == o.long_side && candidate == o.candidate;
  }
};

inline Candidate classify(uint32_t s, uint32_t l) {
  if (s < 320 || l < s || l > 8192) return unknown;
  if (s * 100 <= l * 60) return cover;
  if (s * 100 >= l * 75) return inner;
  return unknown;
}

// Four little-endian words after IDFD, already decoded by hostlink.
// Reject malformed geometry and inconsistent candidates without replacing the last valid state.
inline bool decode(const uint32_t (&words)[4], State& out) {
  const uint32_t id = words[0], s = words[1], l = words[2], c = words[3];
  if (id > 0x7fffffffu || s < 320 || l < s || l > 8192 || c != classify(s, l)) return false;
  out = {id, s, l, static_cast<Candidate>(c), true};
  return true;
}
} // namespace idroid::duo_host_display
