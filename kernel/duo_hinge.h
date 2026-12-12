// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace idroid::duo_hinge {
inline constexpr uint32_t kMagic = 0x48464449; // IDFH
inline constexpr uint32_t kUnknownAngle = 0xffffffffu;
enum Posture : uint32_t { unknown = 0, closed = 1, open = 2 };
struct Sample {
  uint32_t angle = kUnknownAngle;
  Posture posture = unknown;
  bool valid() const { return angle <= 180; }
  bool same(const Sample& o) const { return angle == o.angle && posture == o.posture; }
};
inline bool decode(const uint32_t (&w)[4], Sample& out) {
  if (w[0] != 1 || w[3] != 0 || w[2] > open) return false;
  if (w[1] == kUnknownAngle) {
    if (w[2] != unknown) return false;
  } else {
    if (w[1] > 180 || (w[1] <= 15 && w[2] != closed) ||
        (w[1] >= 30 && w[2] != open)) return false;
  }
  out = {w[1], static_cast<Posture>(w[2])};
  return true;
}
// Reference port's project-defined HID payload, NOT an established Apple hinge ABI.
struct VendorEvent {
  uint32_t size = 36, type = 1, options = 0, depth = 0;
  uint16_t usage_page = 0xff00, usage = 1;
  uint32_t version = 1, length = 8, panel = 0, angle = 0;
};
static_assert(sizeof(VendorEvent) == 36);
inline VendorEvent report(unsigned panel, const Sample& sample) {
  VendorEvent e;
  e.panel = panel;
  e.angle = sample.angle;
  return e;
}
} // namespace idroid::duo_hinge
