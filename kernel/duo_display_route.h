// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "duo_host_display.h"

namespace idroid::duo_display_route {
inline constexpr unsigned kCover = 0, kInner = 1, kCount = 2;
inline constexpr uint32_t kFrameMagic = 0x32464449; // IDF2
inline constexpr uint32_t kPowerMagic = 0x32504449; // IDP2
constexpr unsigned select(duo_host_display::Candidate candidate) {
  // Deterministic on reconnect as well as a live connection.
  return candidate == duo_host_display::inner ? kInner : kCover;
}
struct Route {
  unsigned panel = kCover;
  uint64_t revision = 0;
  bool tagged = false;
  bool sample(duo_host_display::Candidate candidate) {
    const unsigned next = select(candidate);
    if (tagged && panel == next) return false;
    tagged = true;
    panel = next;
    ++revision;
    return true;
  }
};
} // namespace idroid::duo_display_route
