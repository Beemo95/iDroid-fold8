// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <limits>

namespace idroid::duo_cpa {

// Conservative scalar FEAT_CPA subset. The caller supplies the upper bound of
// the guest VA range. Untagged bases/results within this range cannot change
// the high address byte. Decline all other cases, rather than silently removing
// the architectural pointer check or guessing a poisoned result.
inline __int128 signed_word(uint64_t x) {
  return (x >> 63) ? static_cast<__int128>(x) - (static_cast<__int128>(1) << 64) : x;
}

template<class Word, class Stack>
inline bool emulate(uint32_t insn, Word* regs, Stack& sp, uint64_t limit) {
  const uint32_t addsub = insn & 0xffe0e000u;
  const uint32_t mul = insn & 0xffe08000u;
  const bool add = addsub == 0x9a002000u, sub = addsub == 0xda002000u;
  const bool madd = mul == 0x9b600000u, msub = mul == 0x9b608000u;
  if (!add && !sub && !madd && !msub) return false;
  // Bound the accepted VA domain even if a caller supplies an invalid limit.
  if (limit >= (uint64_t{1} << 56)) return false;
  const unsigned d = insn & 31, n = (insn >> 5) & 31, m = (insn >> 16) & 31;
  const auto x = [&](unsigned r) -> uint64_t { return r == 31 ? 0 : regs[r]; };
  uint64_t base;
  __int128 offset;
  if (add || sub) {
    base = n == 31 ? sp : x(n);
    offset = signed_word(x(m)) * (uint64_t{1} << ((insn >> 10) & 7));
  } else {
    base = x((insn >> 10) & 31);
    offset = signed_word(x(n)) * signed_word(x(m));
  }
  if (base > limit || offset < std::numeric_limits<int64_t>::min() ||
      offset > std::numeric_limits<int64_t>::max()) return false;
  const __int128 result = static_cast<__int128>(base) + ((sub || msub) ? -offset : offset);
  if (result < 0 || result > limit) return false;
  // Register 31 is SP for ADDPT/SUBPT, XZR for MADDPT/MSUBPT.
  if (d != 31) regs[d] = static_cast<uint64_t>(result);
  else if (add || sub) sp = static_cast<uint64_t>(result);
  return true;
}

}  // namespace idroid::duo_cpa
