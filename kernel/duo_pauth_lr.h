// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstring>

namespace idroid::duo_pauth_lr {
// Decode the explicit FEAT_PAuth_LR instructions. The experimental backend
// uses host IA/IB authentication with a derived two-modifier value; it is not
// bit-identical to Apple's implementation-defined PAC2 algorithm.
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

// Guest compatibility only. Derive a modifier from both complete operands;
// the real PAC remains computed by the native, enabled IA or IB key. This
// is an implementation-defined guest scheme, not an Apple PAC2 wire format.
// SplitMix-style avalanche, with distinct positions and a domain constant.
inline uint64_t mix(uint64_t v) {
  v ^= v >> 30; v *= 0xbf58476d1ce4e5b9ull;
  v ^= v >> 27; v *= 0x94d049bb133111ebull;
  return v ^ (v >> 31);
}
inline uint64_t modifier(uint64_t first,uint64_t second) {
  return mix(first ^ 0x37bb4d9fe9c10a65ull) ^
         mix(second ^ 0xb7e151628aed2a6bull);
}
using Sign = uint64_t (*)(bool,uint64_t,uint64_t);
using Strip = uint64_t (*)(uint64_t);
struct Backend { Sign sign; Strip strip; };
enum class Result { unhandled, done, rejected };

// Native PACM is a NOP on Fold8. Rewrite only known code ranges, not data.
// Reserve UDF encodings for the hint and PACM-dependent operations. Explicit
// LR instructions already trap on this CPU. Leave ordinary PACIA/DA alone.
inline constexpr uint32_t hints[] = {
  0xd50324ff, // PACM
  0xd503233f,0xd503237f, // PACIASP, PACIBSP
  0xd50323bf,0xd50323ff, // AUTIASP, AUTIBSP
  0xd503211f,0xd503215f, // PACIA1716, PACIB1716
  0xd503219f,0xd50321df, // AUTIA1716, AUTIB1716
  0xd65f0bff,0xd65f0fff  // RETAA, RETAB
};
inline constexpr uint32_t udf_base=0x0000d9a0u;
inline bool software_enabled=false;
inline uint32_t rewrite_word(uint32_t w) {
  if (!software_enabled) return w;
  for (unsigned i=0;i<sizeof(hints)/sizeof(hints[0]);++i)
    if(w==hints[i]) return udf_base+i;
  return w;
}
inline bool is_rewritten(uint32_t w) {
  return w>=udf_base && w-udf_base<sizeof(hints)/sizeof(hints[0]);
}
inline thread_local bool pacm=false;
inline void reset_state() { pacm=false; }

// State is passed explicitly for host fixtures and per-thread signal contexts.
// Auth never branches or mutates registers after a failed signature check.
template<class Word,class PC,class SP>
inline Result execute(uint32_t word, Word* r, PC& pc, SP sp, bool& state,
                      Backend backend,uint64_t lo,uint64_t hi) {
  using K=Instruction::Kind; using S=Instruction::Source;
  bool dual=true;
  Instruction op=decode(word);
  if (is_rewritten(word)) {
    unsigned n=word-udf_base;
    if(n==0) { state=true; pc+=4; return Result::done; }
    bool b=(n%2)==0;
    if(n<=2) op={"PACIxSP",K::sign,S::pc,b,0};
    else if(n<=4) op={"AUTIxSP",K::auth,S::reg,b,16};
    else if(n<=6) op={"PACIx1716",K::sign,S::x15,b,0};
    else if(n<=8) op={"AUTIx1716",K::auth,S::x15,b,0};
    else op={"RETAx",K::ret,S::reg,b,16};
    dual=state;
  }
  if(!op.name || op.kind==K::hint) return Result::unhandled;
  if(!backend.sign || !backend.strip || lo>=hi || pc<lo || pc>=hi || (pc&3))
    return Result::rejected;
  const bool reg_pair=op.source==S::x15;
  const unsigned d=reg_pair?17:30;
  const uint64_t first=reg_pair?r[16]:uint64_t(sp);
  uint64_t second=0;
  switch(op.source) {
    case S::pc: second=pc; break;
    case S::immediate:
      if(op.operand>pc) return Result::rejected;
      second=pc-op.operand; break;
    case S::reg: second=op.operand==31?0:r[op.operand]; break;
    case S::x15: second=r[15]; break;
    case S::none: return Result::rejected;
  }
  const uint64_t mod=dual?modifier(first,second):first;
  const uint64_t raw=r[d];
  const uint64_t pointer=op.kind==K::sign?raw:backend.strip(raw);
  // The dyld entry has no caller: LR starts at zero, and a PACIBSPPC
  // prologue may sign that value before calling any other routine.
  // Signing/authenticating zero is valid for non-branching instructions.
  // Never permit an authenticated return to address zero.
  if ((pointer!=0 && (pointer<lo || pointer>=hi || (pointer&3))) ||
      (pointer==0 && op.kind==K::ret)) return Result::rejected;
  const uint64_t signed_value=backend.sign(op.key_b,pointer,mod);
  if(op.kind==K::sign) {
    if(backend.strip(signed_value)!=pointer) return Result::rejected;
    r[d]=signed_value; pc+=4; return Result::done;
  }
  if(signed_value!=raw) return Result::rejected;
  if(op.kind==K::ret) { pc=pointer; return Result::done; }
  r[d]=pointer; pc+=4; return Result::done;
}
#if defined(__aarch64__)
extern "C" uint64_t duo_sign_ia(uint64_t,uint64_t);
extern "C" uint64_t duo_sign_ib(uint64_t,uint64_t);
extern "C" uint64_t duo_strip_ia(uint64_t);
inline uint64_t native_sign(bool b,uint64_t p,uint64_t m) {
  return b?duo_sign_ib(p,m):duo_sign_ia(p,m);
}
inline Backend native_backend() { return {native_sign,duo_strip_ia}; }
#endif
}
