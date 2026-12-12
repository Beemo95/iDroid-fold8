// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_gate.h"
#include <cassert>
#include <cstdio>
using namespace idroid::duo_gate;
static uint64_t sum(uint64_t a,uint64_t b,uint64_t c){return a+b+c;}
static uint64_t illegal(uint64_t,uint64_t,uint64_t){raise(SIGILL);return 0;}
static uint64_t fault(uint64_t,uint64_t,uint64_t){raise(SIGSEGV);return 0;}
static uint64_t error(uint64_t,uint64_t,uint64_t){_exit(2);}
int main(){
  assert(probe(sum,1,2,3,6)==Result::match);
  assert(probe(sum,1,2,3,7)==Result::mismatch);
  assert(probe(illegal,0,0,0,0)==Result::illegal);
  assert(probe(fault,0,0,0,0)==Result::fault);
  assert(probe(error,0,0,0,0)==Result::error);
  puts("duo_gate_test PASS");
}
