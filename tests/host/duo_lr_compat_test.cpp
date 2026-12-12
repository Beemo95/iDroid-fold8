// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_pauth_lr.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace idroid::duo_pauth_lr;
// Deterministic mock only, not a PAC implementation or a security test.
static constexpr uint64_t mask=(1ull<<48)-1;
uint64_t sign(bool b,uint64_t p,uint64_t m) { return p | ((mix(p^m^(b?0x18ull:0x39ull))&0xffff)<<48); }
uint64_t strip(uint64_t p) {return p&mask;}
int main(){
 constexpr uint64_t lo=0x100000000ull,hi=0x1800000000ull,site=lo+0x1000,sp=lo+0x8000,target=lo+0x4000;
 uint64_t r[31]{},pc=site;bool state=false;Backend backend{sign,strip};
 auto run=[&](uint32_t w){return execute(w,r,pc,sp,state,backend,lo,hi);};
 assert(rewrite_word(hints[0])==hints[0]);
 software_enabled=true;
 for(unsigned i=0;i<sizeof(hints)/sizeof(hints[0]);++i) assert(rewrite_word(hints[i])==udf_base+i);
 assert(rewrite_word(0xd503201f)==0xd503201f);
 assert(run(0xd503201f)==Result::unhandled);
 for(bool b:{false,true}){
   pc=site;r[30]=target;state=false;
   assert(run(b?0xdac1a7feu:0xdac1a3feu)==Result::done);
   uint64_t signed_lr=r[30];
   pc=site+8;assert(run(b?0xf3a0005fu:0xf380005fu)==Result::done&&r[30]==target);
   r[30]=signed_lr;pc=site+8;assert(run(b?0x5520005fu:0x5500005fu)==Result::done&&pc==target);
   r[30]=signed_lr;pc=site+8;r[1]=site;assert(run(b?0xdac1943eu:0xdac1903eu)==Result::done&&r[30]==target);
   unsigned rejects=0;
   for(unsigned i=1;i<=64;++i){
     r[30]=signed_lr;pc=site+8;r[1]=site+4*i;
     if(run(b?0xdac1943eu:0xdac1903eu)==Result::rejected){++rejects;assert(r[30]==signed_lr&&pc==site+8);}
   }
   assert(rejects>0);
   pc=site-4;r[30]=target;assert(run(udf_base)==Result::done&&state);
   assert(run(udf_base+(b?2:1))==Result::done&&r[30]==signed_lr);
   pc=site+8;r[16]=site;assert(run(udf_base+(b?10:9))==Result::done&&pc==target);
   pc=site;r[17]=target;r[15]=site;r[16]=sp;
   assert(run(b?0xdac18ffeu:0xdac18bfeu)==Result::done);
   assert(run(b?0xdac1bffeu:0xdac1bbfeu)==Result::done&&r[17]==target);
   pc=site;r[30]=0x1234;assert(run(b?0xdac1a7feu:0xdac1a3feu)==Result::rejected&&pc==site);
   pc=site;state=false;r[30]=target;assert(run(udf_base+(b?2:1))==Result::done&&r[30]==sign(b,target,sp));
   pc=site+8;assert(run(udf_base+(b?4:3))==Result::done&&r[30]==target);
 }
 // Exact Dyld entry failure from V68AP 24B91034 on Fold8.
 // A zero LR must be signed, not treated as an invalid branch target.
 constexpr uint64_t entry_site=0x104003b78ull, entry_sp=0x16ffffd00ull;
 for(bool b:{false,true}) {
   uint64_t entry_regs[31]{};
   uint64_t entry_pc=entry_site;
   bool entry_state=false;
   auto run_entry=[&](uint32_t w) {
     return execute(w,entry_regs,entry_pc,entry_sp,entry_state,backend,lo,hi);
   };
   assert(run_entry(b?0xdac1a7feu:0xdac1a3feu)==Result::done);
   const auto signed_null=entry_regs[30];
   assert(entry_pc==entry_site+4 && strip(signed_null)==0);
   assert(signed_null==sign(b,0,modifier(entry_sp,entry_site)));
   entry_pc=entry_site+8;
   assert(run_entry(b?0xf3a0005fu:0xf380005fu)==Result::done && entry_regs[30]==0);
   entry_regs[30]=signed_null;
   entry_pc=entry_site+8;
   assert(run_entry(b?0x5520005fu:0x5500005fu)==Result::rejected);
   assert(entry_pc==entry_site+8 && entry_regs[30]==signed_null);
   entry_regs[30]=signed_null^(1ull<<63);
   const auto corrupted=entry_regs[30];
   assert(run_entry(b?0xf3a0005fu:0xf380005fu)==Result::rejected);
   assert(entry_regs[30]==corrupted && entry_pc==entry_site+8);
 }
 std::puts("duo_lr_compat_test PASS (mock backend; no native/device execution)");
}
