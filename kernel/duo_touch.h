// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cmath>
#include <cstdint>

namespace idroid::duo_touch {
inline constexpr uint32_t kMagic = 0x32544449; // IDT2
inline bool decode(uint32_t word, bool tagged, unsigned selected, unsigned& panel, unsigned& finger) {
  if (!tagged && word >= 5) return false;
  if (tagged && (word & ~0x107u)) return false;
  panel = tagged ? word >> 8 : 0;
  finger = word & 7;
  return finger < 5 && panel <= 1 && panel == selected;
}
inline bool valid_coordinates(float x, float y) {
  return std::isfinite(x) && std::isfinite(y);
}
} // namespace idroid::duo_touch
