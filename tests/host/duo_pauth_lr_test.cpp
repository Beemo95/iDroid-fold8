// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_pauth_lr.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <initializer_list>
using namespace idroid::duo_pauth_lr;
int main() {
  using K = Instruction::Kind;
  using S = Instruction::Source;
  const struct {uint32_t word; const char* name; K kind; S source; bool b; uint32_t operand;} cases[] = {
    {0xdac1a3fe,"PACIASPPC",K::sign,S::pc,false,0},
    {0xdac1a7fe,"PACIBSPPC",K::sign,S::pc,true,0},
    {0xdac183fe,"PACNBIASPPC",K::sign,S::pc,false,0},
    {0xdac187fe,"PACNBIBSPPC",K::sign,S::pc,true,0},
    {0xdac18bfe,"PACIA171615",K::sign,S::x15,false,0},
    {0xdac18ffe,"PACIB171615",K::sign,S::x15,true,0},
    {0xdac1bbfe,"AUTIA171615",K::auth,S::x15,false,0},
    {0xdac1bffe,"AUTIB171615",K::auth,S::x15,true,0},
    {0xf380003f,"AUTIASPPC",K::auth,S::immediate,false,4},
    {0xf3a0005f,"AUTIBSPPC",K::auth,S::immediate,true,8},
    {0x5500007f,"RETAASPPC",K::ret,S::immediate,false,12},
    {0x5520009f,"RETABSPPC",K::ret,S::immediate,true,16},
    {0xdac1903e,"AUTIASPPCR",K::auth,S::reg,false,1},
    {0xdac1943e,"AUTIBSPPCR",K::auth,S::reg,true,1},
    {0xd65f0be1,"RETAASPPCR",K::ret,S::reg,false,1},
    {0xd65f0fe1,"RETABSPPCR",K::ret,S::reg,true,1},
    {0xd50324ff,"PACM",K::hint,S::none,false,0},
  };
  for (const auto& c : cases) {
    auto d=decode(c.word);
    assert(d.name && !std::strcmp(d.name,c.name));
    assert(d.kind==c.kind && d.source==c.source && d.key_b==c.b && d.operand==c.operand);
  }
  assert(decode(0x551fffff).operand==262140);
  assert(decode(0xdac193fe).operand==31);
  for (uint32_t w : {0xd65f0bffu,0xd65f0fffu,0xd65f03c0u,0xd503201fu,0xd503233fu,0xdac10020u})
    assert(!decode(w).name);
  std::puts("duo_pauth_lr_test PASS");
}
