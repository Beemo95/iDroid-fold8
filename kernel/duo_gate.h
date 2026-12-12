// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cerrno>
#include <cstdint>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

namespace idroid::duo_gate {
using Fixture = uint64_t (*)(uint64_t,uint64_t,uint64_t);
enum class Result { match, mismatch, illegal, fault, error };
// Before guest initialization: isolate unsupported instructions and bad PAC
// authentication in a short-lived child. No key changes or guest files.
inline Result probe(Fixture fn,uint64_t a,uint64_t b,uint64_t c,uint64_t expected) {
  const pid_t child=fork();
  if(child<0) return Result::error;
  if(!child) {
    const rlimit no_core{0,0};
    if(setrlimit(RLIMIT_CORE,&no_core)) _exit(2);
    alarm(3);
    _exit(fn(a,b,c)==expected?0:1);
  }
  int status=0;
  pid_t got;
  do {got=waitpid(child,&status,0);} while(got<0 && errno==EINTR);
  if(got!=child) return Result::error;
  if(WIFSIGNALED(status)) {
    const int sig=WTERMSIG(status);
    if(sig==SIGILL) return Result::illegal;
    if(sig==SIGSEGV || sig==SIGBUS) return Result::fault;
    return Result::error;
  }
  if(!WIFEXITED(status)) return Result::error;
  return WEXITSTATUS(status)==0?Result::match:WEXITSTATUS(status)==1?Result::mismatch:Result::error;
}
bool native_check();
}
