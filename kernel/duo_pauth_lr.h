// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace idroid::duo_pauth_lr {
// Explicit FEAT_PAuth_LR forms only. PACM is a hint, not a SIGILL fallback.
// A missing two-modifier primitive cannot be replaced with single-modifier PAC.
struct Instruction {
  const char* name;
  enum class Kind { sign, auth, ret, hint } kind;
  enum class Source { pc, immediate, reg, x15, none } source;
  bool key_b;
  uint32_t operand;
};
inline Instruction decode(uint32_t w) {
  using K = Instruction::Kind;
  using S = Instruction::Source;
  switch (w) {
    case 0xdac1a3fe: return {"PACIASPPC",K::sign,S::pc,false,0};
    case 0xdac1a7fe: return {"PACIBSPPC",K::sign,S::pc,true,0};
    case 0xdac183fe: return {"PACNBIASPPC",K::sign,S::pc,false,0};
    case 0xdac187fe: return {"PACNBIBSPPC",K::sign,S::pc,true,0};
    case 0xdac18bfe: return {"PACIA171615",K::sign,S::x15,false,0};
    case 0xdac18ffe: return {"PACIB171615",K::sign,S::x15,true,0};
    case 0xdac1bbfe: return {"AUTIA171615",K::auth,S::x15,false,0};
    case 0xdac1bffe: return {"AUTIB171615",K::auth,S::x15,true,0};
    case 0xd50324ff: return {"PACM",K::hint,S::none,false,0};
  }
  const uint32_t imm = ((w >> 5) & 0xffffu)*4;
  switch (w & 0xffe0001fu) {
    case 0xf380001f: return {"AUTIASPPC",K::auth,S::immediate,false,imm};
    case 0xf3a0001f: return {"AUTIBSPPC",K::auth,S::immediate,true,imm};
    case 0x5500001f: return {"RETAASPPC",K::ret,S::immediate,false,imm};
    case 0x5520001f: return {"RETABSPPC",K::ret,S::immediate,true,imm};
  }
  switch (w & 0xfffffc1fu) {
    case 0xdac1901e: return {"AUTIASPPCR",K::auth,S::reg,false,(w>>5)&31};
    case 0xdac1941e: return {"AUTIBSPPCR",K::auth,S::reg,true,(w>>5)&31};
  }
  if ((w&31) != 31) {
    switch (w & 0xffffffe0u) {
      case 0xd65f0be0: return {"RETAASPPCR",K::ret,S::reg,false,w&31};
      case 0xd65f0fe0: return {"RETABSPPCR",K::ret,S::reg,true,w&31};
    }
  }
  return {nullptr,K::hint,S::none,false,0};
}
}
