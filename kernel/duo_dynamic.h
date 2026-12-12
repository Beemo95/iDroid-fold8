// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace idroid::duo_dynamic {
// Candidate v3 layout from Apple's public DynamicRegion and the existing loader.
// The pinned x1 firmware's consumption of this structure is not yet verified.
inline constexpr char kCryptex[] = "/System/Cryptexes/OS";
inline constexpr char kDirectory[] = "/System/Cryptexes/OS/System/Library/Caches/com.apple.dyld";
inline constexpr char kCache[] = "/System/Cryptexes/OS/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e_x1";
using Bytes = std::array<uint8_t, 512>;
inline void put(Bytes& b, size_t at, uint64_t value, size_t n) {
  for (size_t i = 0; i < n; ++i) b[at+i] = static_cast<uint8_t>(value >> (i*8));
}
inline Bytes encode(uint32_t guest_dev, uint64_t inode) {
  Bytes b{};
  static constexpr char magic[] = "dyld_data    v3";
  static_assert(sizeof magic == 16);
  static_assert(80 + sizeof kCryptex <= 256 && 256 + sizeof kCache <= 512);
  memcpy(b.data(), magic, sizeof magic);
  put(b, 16, guest_dev, 4);
  put(b, 24, inode, 8);
  put(b, 32, 80, 4);
  put(b, 36, 256, 4);
  memcpy(b.data()+80, kCryptex, sizeof kCryptex);
  memcpy(b.data()+256, kCache, sizeof kCache);
  // Conservative baseline variant flags: no optional CPU feature advertised.
  return b;
}
// Requires an exclusively owned, unused anonymous PROT_NONE reservation.
// On success caller publishes the allocator mark; on failure the range is reset.
bool place(uint64_t addr, uint64_t size, const Bytes& bytes);
}
