// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace idroid::duo_scanout {
inline constexpr uint32_t kBGRA = 0x42475241, kRGBA = 0x52474241, kRGhA = 0x52476841;
enum class Format { invalid, bgra8, rgba8, rgba16f };
inline Format layout(uint64_t width, uint64_t height, uint64_t stride, uint64_t alloc,
                     uint32_t fourcc, uint32_t bpe, uint32_t planes,
                     uint32_t ew, uint32_t eh, bool strict) {
  if (!width || !height || width > 8192 || height > 8192 || planes || ew != 1 || eh != 1)
    return Format::invalid;
  Format fmt = Format::invalid;
  if (fourcc == kRGhA && bpe == 8) fmt = Format::rgba16f;
  else if (bpe == 4 && (!strict || fourcc == kBGRA)) fmt = Format::bgra8;
  else if (bpe == 4 && fourcc == kRGBA) fmt = Format::rgba8;
  if (fmt == Format::invalid) return fmt;
  const uint64_t row = width * (fmt == Format::rgba16f ? 8 : 4);
  // Division avoids overflow even when the guest supplies UINT64_MAX stride.
  if (stride < row || alloc < row || height - 1 > (alloc - row) / stride)
    return Format::invalid;
  return fmt;
}
inline void opaque8(const uint8_t* src, uint8_t* dst, bool rgba) {
  dst[0] = src[rgba ? 0 : 2];
  dst[1] = src[1];
  dst[2] = src[rgba ? 2 : 0];
  dst[3] = 255;
}
}
