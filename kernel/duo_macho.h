// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace idroid::duo_macho {
constexpr uint64_t page = 0x4000, limit = 256ull << 20;
struct Segment { uint64_t addr, size, offset, bytes; uint32_t prot; };
struct Code { uint64_t addr, size; };
struct Plan { std::vector<Segment> segments; std::vector<Code> code; uint64_t mh=0, entry=0, low=0, high=0; };
inline uint64_t rd(const uint8_t* p, unsigned n) {
  uint64_t v=0;
  for (unsigned i=0;i<n;++i) v |= uint64_t(p[i]) << (8*i);
  return v;
}
// Parse only thin ARM64 executable/dylinker headers; no guest mapping on failure.
inline bool parse(const uint8_t* h, size_t n, uint64_t length, uint32_t type, Plan& out) {
  if (!h || n<32 || length<n || (type!=2 && type!=7) || rd(h,4)!=0xfeedfacf ||
      rd(h+4,4)!=0x0100000c || rd(h+12,4)!=type) return false;
  const uint64_t count=rd(h+16,4), size=rd(h+20,4);
  if (!count || count>4096 || size>4u*1024*1024 || size!=n-32 || count>size/8) return false;
  Plan p;
  bool has_header=false, has_entry=false;
  size_t off=32;
  for (uint64_t i=0;i<count;++i) {
    if (n-off<8) return false;
    const auto* c=h+off;
    uint64_t cmd=rd(c,4), len=rd(c+4,4);
    if (len<8 || len%8 || len>n-off) return false;
    if (cmd==0x19) {
      if (len<72 || rd(c+64,4)>(len-72)/80) return false;
      Segment s{rd(c+24,8),rd(c+32,8),rd(c+40,8),rd(c+48,8),static_cast<uint32_t>(rd(c+60,4))};
      const uint64_t max=rd(c+56,4);
      if (memcmp(c+8,"__PAGEZERO",11)==0) {
        if (type!=2 || s.addr || s.bytes || s.prot || max || s.offset || s.size%page) return false;
      } else if (s.size) {
        if (s.addr%page || s.size%page || s.offset%page || s.addr>UINT64_MAX-s.size ||
            s.size>limit || s.bytes>s.size || s.offset>length || s.bytes>length-s.offset ||
            max&~7ull || s.prot&~max || (s.prot&6)==6) return false;
        if (!s.offset && s.bytes) {
          if (has_header || s.bytes<n || !(s.prot&1)) return false;
          has_header=true; p.mh=s.addr;
        }
        p.segments.push_back(s);
        if (s.prot&4) {
          const uint64_t sections=rd(c+64,4);
          for (uint64_t j=0;j<sections;++j) {
            const auto* sec=c+72+j*80;
            const uint64_t flags=rd(sec+64,4);
            if (!(flags&0x80000400u)) continue; // pure/some instructions
            const uint64_t a=rd(sec+32,8), z=rd(sec+40,8), file=rd(sec+48,4);
            if (!z) continue;
            const auto section_type=flags&0xff, stub=rd(sec+72,4);
            if ((section_type!=0 && (section_type!=8 || !stub || stub%4 || z%stub)) ||
                a%4 || z%4 || a<s.addr || a-s.addr>s.bytes ||
                z>s.bytes-(a-s.addr) || file!=s.offset+(a-s.addr)) return false;
            p.code.push_back({a,z});
          }
        }
      } else if (s.bytes) return false;
    } else if (cmd==5 && type==7) {
      if (len<288 || rd(c+8,4)!=6 || rd(c+12,4)!=68 || has_entry) return false;
      p.entry=rd(c+272,8); has_entry=true;
    }
    off+=len;
  }
  if (off!=n || !has_header || p.segments.empty() || (type==7 && !has_entry)) return false;
  std::sort(p.segments.begin(),p.segments.end(),[](auto& a,auto& b){return a.addr<b.addr;});
  p.low=p.segments.front().addr; p.high=p.low;
  bool executable=false;
  for (const auto& s:p.segments) {
    if (s.addr<p.high || s.addr+s.size-p.low>limit) return false;
    p.high=s.addr+s.size;
    if ((s.prot&4) && p.entry>=s.addr && p.entry-s.addr<s.bytes) executable=true;
  }
  if (type==7 && (p.low!=0 || p.entry%4 || !executable)) return false;
  std::sort(p.code.begin(),p.code.end(),[](auto& a,auto& b){return a.addr<b.addr;});
  uint64_t code_end=0;
  for (const auto& c:p.code) {
    if(c.addr<code_end) return false;
    code_end=c.addr+c.size;
  }
  out=std::move(p); return true;
}
}

namespace idroid::loader { struct Image; }
namespace idroid::duo_macho {
bool map_image(const char* guest, uint32_t type, loader::Image& out);
}
