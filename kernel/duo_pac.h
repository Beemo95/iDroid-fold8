// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "duo_fixups.h"

namespace idroid::duo_pac {
// arm64e ABI: overwrite the upper 16 bits with the constant discriminator.
inline uint64_t modifier(const duo_fixups::Pointer& p, uint64_t storage) {
  return p.address_diversity ? (storage & 0x0000ffffffffffffull) |
      (uint64_t{p.diversity} << 48) : p.diversity;
}
// Read-only capability check. Does not enable, disable or reset any key.
bool available();
// Callback for a synchronous staging operation on a checked native thread.
// Caller must not change keys or transfer the signed data to another key domain.
bool sign(void*, const duo_fixups::Pointer& p, uint64_t storage, uint64_t& result);
}
