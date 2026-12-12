// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_gate.h"
#include "duo_cpa.h"
#include "duo_pauth_lr.h"
#include "duo_pac_policy.h"
#include "vm.h"
#include <cstdio>

#define FIXTURE(name) extern "C" uint64_t name(uint64_t,uint64_t,uint64_t)
FIXTURE(duo_addpt); FIXTURE(duo_subpt); FIXTURE(duo_maddpt); FIXTURE(duo_msubpt);
FIXTURE(duo_paca); FIXTURE(duo_pacb); FIXTURE(duo_paca_bad_site); FIXTURE(duo_pacb_bad_site);
FIXTURE(duo_lr_aut_a); FIXTURE(duo_lr_aut_b); FIXTURE(duo_lr_reg_aut_a); FIXTURE(duo_lr_reg_aut_b);
FIXTURE(duo_lr_reg_ret_a); FIXTURE(duo_lr_reg_ret_b); FIXTURE(duo_lr_hint_a); FIXTURE(duo_lr_hint_b);
FIXTURE(duo_lr_regs_a); FIXTURE(duo_lr_regs_b); FIXTURE(duo_lr_hint_bad_a); FIXTURE(duo_lr_hint_bad_b);
#undef FIXTURE

namespace idroid::duo_gate {
namespace {
bool software_lr_check() {
  using namespace duo_pauth_lr;
  constexpr uint64_t lo=vm::kGuestLo,hi=vm::kGuestHi,site=lo+0x1000,sp=lo+0x8000,target=lo+0x4000;
  const auto backend=native_backend();
  bool ok=true;
  for (bool b : {false,true}) {
    uint64_t r[31]{},pc=site; bool state=false;
    r[30]=target;
    auto run=[&](uint32_t w){return execute(w,r,pc,sp,state,backend,lo,hi);};
    const auto sign=b?0xdac1a7feu:0xdac1a3feu;
    const auto auth=b?0xf3a0005fu:0xf380005fu;
    const auto ret=b?0x5520005fu:0x5500005fu;
    const auto regauth=b?0xdac1943eu:0xdac1903eu;
    const auto regret=b?0xd65f0fe1u:0xd65f0be1u;
    ok &= run(sign)==duo_pauth_lr::Result::done;
    const auto signed_lr=r[30];
    pc=site+8; ok &= run(auth)==duo_pauth_lr::Result::done && r[30]==target;
    r[30]=signed_lr; pc=site+8; ok &= run(ret)==duo_pauth_lr::Result::done && pc==target;
    r[1]=site; r[30]=signed_lr; pc=site+8;
    ok &= run(regauth)==duo_pauth_lr::Result::done && r[30]==target;
    r[30]=signed_lr; pc=site+8; ok &= run(regret)==duo_pauth_lr::Result::done && pc==target;
    // Finite PAC fields can collide. Require observed rejection of changed
    // second modifiers, and ensure rejection never changes registers or PC.
    unsigned rejected=0;
    for(unsigned i=1;i<=64;++i) {
      r[30]=signed_lr; r[1]=site+4*i; pc=site+8;
      if(run(regauth)==duo_pauth_lr::Result::rejected) {
        ++rejected; ok &= r[30]==signed_lr && pc==site+8;
      }
    }
    ok &= rejected>0;
    // PACM (rewritten hint), then the legacy signing hint using both operands.
    pc=site-4; state=false; r[30]=target;
    ok &= run(udf_base)==duo_pauth_lr::Result::done && state && pc==site;
    ok &= run(udf_base+(b?2:1))==duo_pauth_lr::Result::done && r[30]==signed_lr;
    pc=site+8; r[16]=site;
    ok &= run(udf_base+(b?10:9))==duo_pauth_lr::Result::done && pc==target;
    // Explicit register-pair form operates on X17, not the LR.
    pc=site; r[17]=target; r[16]=sp; r[15]=site;
    ok &= run(b?0xdac18ffeu:0xdac18bfeu)==duo_pauth_lr::Result::done;
    ok &= run(b?0xdac1bffeu:0xdac1bbfeu)==duo_pauth_lr::Result::done && r[17]==target;
    fprintf(stderr,"Duo software LR key %c: wrong-modifier rejects=%u/64\n",b?'B':'A',rejected);
  }
  return ok;
}
}
bool native_check() {
  constexpr uint64_t base=0x100000000ull;
  struct Case { const char* name; Fixture fn; uint64_t a,b,c,want; Result expected; uint32_t scalar = 0; };
  const Case cases[]={
    {"addpt",duo_addpt,base,7,0,base+7,Result::match,0x9a012000u},
    {"subpt",duo_subpt,base,7,0,base-7,Result::match,0xda012000u},
    {"maddpt",duo_maddpt,3,5,base,base+15,Result::match,0x9b610800u},
    {"msubpt",duo_msubpt,3,5,base,base-15,Result::match,0x9b618800u},
    {"paciasppc",duo_paca,0,0,0,37,Result::match},
    {"pacibsppc",duo_pacb,0,0,0,37,Result::match},
    {"paca_wrong_site",duo_paca_bad_site,0,0,0,37,Result::fault},
    {"pacb_wrong_site",duo_pacb_bad_site,0,0,0,37,Result::fault},
    {"autiasppc",duo_lr_aut_a,0,0,0,37,Result::match},
    {"autibsppc",duo_lr_aut_b,0,0,0,37,Result::match},
    {"autiasppcr",duo_lr_reg_aut_a,0,0,0,37,Result::match},
    {"autibsppcr",duo_lr_reg_aut_b,0,0,0,37,Result::match},
    {"retaasppcr",duo_lr_reg_ret_a,0,0,0,37,Result::match},
    {"retabsppcr",duo_lr_reg_ret_b,0,0,0,37,Result::match},
    {"pacm_a",duo_lr_hint_a,0,0,0,37,Result::match},
    {"pacm_b",duo_lr_hint_b,0,0,0,37,Result::match},
    {"pacm_a_wrong_site",duo_lr_hint_bad_a,0,0,0,37,Result::fault},
    {"pacm_b_wrong_site",duo_lr_hint_bad_b,0,0,0,37,Result::fault},
    {"pacia171615",duo_lr_regs_a,0,0,0,37,Result::match},
    {"pacib171615",duo_lr_regs_b,0,0,0,37,Result::match},
  };
  bool scalar_ok=true, lr_ok=true, all_lr_illegal=true;
  for(const auto& c:cases) {
    const auto got=probe(c.fn,c.a,c.b,c.c,c.want);
    // Only the existing bounded CPA emulator is eligible after a real SIGILL.
    bool software = false;
    if (got == Result::illegal && c.scalar) {
      uint64_t regs[31]{c.a,c.b,c.c}, sp = base;
      software = duo_cpa::emulate(c.scalar, regs, sp, vm::kGuestHi) && regs[0] == c.want;
    }
    const bool passed = got == c.expected || software;
    fprintf(stderr,"Duo gate %s: %s (native result=%d expected=%d)\n",
            c.name,software?"scalar fallback":passed?"native pass":"not proven",int(got),int(c.expected));
    if(c.scalar) scalar_ok &= passed;
    else { lr_ok &= passed; all_lr_illegal &= got==Result::illegal; }
  }
  duo_pauth_lr::software_enabled=false;
  if(!lr_ok && all_lr_illegal) {
    // Do not select the software domain on a mixed/partially native CPU.
    duo_pac_policy::Domain native;
    if(duo_pac_policy::capture(native) && software_lr_check()) {
      duo_pauth_lr::software_enabled=true;
      fprintf(stderr,"Duo PAuth_LR: experimental native-PAC-backed software fixtures PASS\n");
      lr_ok=true;
    }
  }
  return scalar_ok && lr_ok;
}
}
