// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_gate.h"
#include <cstdio>

#define FIXTURE(name) extern "C" uint64_t name(uint64_t,uint64_t,uint64_t)
FIXTURE(duo_addpt); FIXTURE(duo_subpt); FIXTURE(duo_maddpt); FIXTURE(duo_msubpt);
FIXTURE(duo_paca); FIXTURE(duo_pacb); FIXTURE(duo_paca_bad_site); FIXTURE(duo_pacb_bad_site);
FIXTURE(duo_lr_aut_a); FIXTURE(duo_lr_aut_b); FIXTURE(duo_lr_reg_aut_a); FIXTURE(duo_lr_reg_aut_b);
FIXTURE(duo_lr_reg_ret_a); FIXTURE(duo_lr_reg_ret_b); FIXTURE(duo_lr_hint_a); FIXTURE(duo_lr_hint_b);
FIXTURE(duo_lr_regs_a); FIXTURE(duo_lr_regs_b); FIXTURE(duo_lr_hint_bad_a); FIXTURE(duo_lr_hint_bad_b);
#undef FIXTURE

namespace idroid::duo_gate {
bool native_check() {
  constexpr uint64_t base=0x100000000ull;
  struct Case { const char* name; Fixture fn; uint64_t a,b,c,want; Result expected; };
  const Case cases[]={
    {"addpt",duo_addpt,base,7,0,base+7,Result::match},
    {"subpt",duo_subpt,base,7,0,base-7,Result::match},
    {"maddpt",duo_maddpt,3,5,base,base+15,Result::match},
    {"msubpt",duo_msubpt,3,5,base,base-15,Result::match},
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
  bool ok=true;
  for(const auto& c:cases) {
    const auto got=probe(c.fn,c.a,c.b,c.c,c.want);
    const bool passed=got==c.expected;
    fprintf(stderr,"Duo native gate %s: %s (result=%d expected=%d)\n",c.name,passed?"pass":"not proven",int(got),int(c.expected));
    ok &= passed;
  }
  return ok;
}
}
