// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "duo_pauth_lr.h"

namespace idroid::duo_entry {
inline constexpr uint64_t kStackTop = 0x170000000ull;
inline constexpr uint64_t kStackSize = 8ull << 20;
inline constexpr uint64_t kStackLo = kStackTop - kStackSize;
// Match the existing guest TLS convention: x18 is guest TSD, TPIDR_EL0
// belongs to the host and is not exposed to the guest.
inline uint32_t tls_word(uint32_t w) {
  switch (w & 0xffffffe0u) {
    case 0xd53bd060u: return 0xaa1203e0u | (w & 31u);
    case 0xd53bd040u: return 0xaa1f03e0u | (w & 31u);
    default: return w;
  }
}
inline size_t rewrite_tls(uint8_t* p, size_t n) {
  size_t hits = 0;
  for (size_t i = 0; i+4 <= n; i+=4) {
    uint32_t old;
    memcpy(&old,p+i,4);
    uint32_t next = duo_pauth_lr::rewrite_word(tls_word(old));
    if (next != old) { memcpy(p+i,&next,4); ++hits; }
  }
  return hits;
}
// Encode KernelArgs into an anonymous stack; all pointers are guest addresses.
// Failure leaves both memory and the output SP unchanged.
inline bool pack(uint8_t* dst, size_t size, uint64_t base, uint64_t mh,
                 const std::vector<std::string>& args, const std::vector<std::string>& env,
                 const std::vector<std::string>& apple, uint64_t& sp) {
  if (!dst || !mh || base%16 || size%16 || size>UINT64_MAX-base || args.empty()) return false;
  size_t count=5, strings=0;
  for (auto* group : {&args,&env,&apple}) {
    if (group->size()>4096) return false;
    count+=group->size();
    for (const auto& s:*group) {
      if (s.size()>4096 || s.find('\0')!=std::string::npos) return false;
      strings+=s.size()+1;
    }
  }
  if (strings>size || count*8+32>size-strings) return false;
  size_t top=size;
  std::vector<uint64_t> words{mh,args.size()};
  for (auto* group : {&args,&env,&apple}) {
    for (const auto& s:*group) {
      top-=s.size()+1;
      memcpy(dst+top,s.c_str(),s.size()+1);
      words.push_back(base+top);
    }
    words.push_back(0);
  }
  top=(top&~size_t{15})-words.size()*8;
  top&=~size_t{15};
  memcpy(dst+top,words.data(),words.size()*8);
  sp=base+top;
  return true;
}
}

namespace idroid::loader { struct Image; struct SharedCache; }
namespace idroid::duo_entry {
// Exclusive VM initialization. A failure requires abandoning the prepared VM.
bool prepare_stack(const loader::Image& exe, const loader::SharedCache& cache,
                   const char* program, uint32_t thread_port, uint64_t& sp,
                   const char* const* argv = nullptr, const char* const* envp = nullptr);
}
