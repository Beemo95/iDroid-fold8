// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <bit>
#include <cstdint>

namespace idroid::duo_cssc {
// Scalar FEAT_CSSC, both register widths. Register 31 is ZR, not SP.
// No flags are modified. Unsigned arithmetic also handles ABS(INT_MIN)
// without signed overflow. Unknown encodings leave all registers untouched.
template<class Word>
inline bool emulate(uint32_t insn, Word* r) {
  const bool wide=insn>>31;
  const uint64_t mask=wide?UINT64_MAX:UINT32_MAX;
  const uint64_t sign=wide?(1ull<<63):(1ull<<31);
  const unsigned rd=insn&31, rn=(insn>>5)&31, rm=(insn>>16)&31;
  auto read=[&](unsigned n)->uint64_t {return n==31?0:uint64_t(r[n])&mask;};
  const uint64_t a=read(rn);
  uint64_t v=0,b=0;
  unsigned kind=0;
  switch(insn&0x7ffffc00u) {
    case 0x5ac02000u: v=(a&sign)?(0-a)&mask:a; break;
    case 0x5ac01c00u: v=std::popcount(a); break;
    case 0x5ac01800u: v=a?std::countr_zero(a):(wide?64:32); break;
    default:
      switch(insn&0x7fe0fc00u) {
        case 0x1ac06000u: kind=0; break;
        case 0x1ac06400u: kind=1; break;
        case 0x1ac06800u: kind=2; break;
        case 0x1ac06c00u: kind=3; break;
        default:
          switch(insn&0x7ffc0000u) {
            case 0x11c00000u: kind=0; break;
            case 0x11c40000u: kind=1; break;
            case 0x11c80000u: kind=2; break;
            case 0x11cc0000u: kind=3; break;
            default: return false;
          }
          b=(insn>>10)&255u;
          if(!(kind&1) && (b&128)) b|=mask^255u;
          goto compare;
      }
      b=read(rm);
    compare:
      // Flipping the sign bit implements signed ordering without casts.
      const uint64_t bias=(kind&1)?0:sign;
      const bool less=(a^bias)<(b^bias);
      v=(kind&2)?(less?a:b):(less?b:a);
      break;
  }
  if(rd!=31) r[rd]=v&mask;
  return true;
}
}
