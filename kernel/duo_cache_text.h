// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace idroid::duo_cache_text {
struct Range { uint64_t addr, size; };
inline uint64_t rd(const uint8_t* p, unsigned n) {
  uint64_t v=0;
  for(unsigned i=0;i<n;++i) v|=uint64_t(p[i])<<(8*i);
  return v;
}
// Input is a cache image's Mach-O header and commands, not the entire cache.
// Only file-backed instruction sections in __TEXT are selected.
inline bool collect(const uint8_t* h,size_t n,uint64_t addr,uint64_t text_size,
                    bool dyld,std::vector<Range>& out) {
  if(!h || n<32 || n>text_size || addr>UINT64_MAX-text_size ||
     rd(h,4)!=0xfeedfacf || rd(h+4,4)!=0x0100000c ||
     (rd(h+12,4)!=6 && !(dyld && rd(h+12,4)==7))) return false;
  const auto count=rd(h+16,4);
  if(!count || count>16384 || rd(h+20,4)!=n-32 || count>(n-32)/8) return false;
  std::vector<Range> ranges;
  bool text=false;
  size_t off=32;
  for(uint64_t i=0;i<count;++i) {
    if(n-off<8) return false;
    const auto* c=h+off;
    const auto len=rd(c+4,4);
    if(len<8 || len%8 || len>n-off) return false;
    if(rd(c,4)==0x19) {
      if(len<72 || rd(c+64,4)>(len-72)/80 || 72+rd(c+64,4)*80!=len) return false;
      const bool is_text=!memcmp(c+8,"__TEXT\0",7);
      if(is_text) {
        const auto size=rd(c+32,8);
        if(text || rd(c+24,8)!=addr || size>text_size || size<n || !(rd(c+60,4)&4)) return false;
        text=true;
        for(uint64_t j=0;j<rd(c+64,4);++j) {
          const auto* s=c+72+j*80;
          const auto a=rd(s+32,8), z=rd(s+40,8), flags=rd(s+64,4);
          if(a<addr || a-addr>size || z>size-(a-addr)) return false;
          if(!(flags&0x80000400u) || !z) continue;
          if((flags&0xff)!=0 || a%4 || z%4 || a-addr<n) return false;
          ranges.push_back({a,z});
        }
      } else if(rd(c+60,4)&4) return false; // unexpected executable segment
    }
    off+=len;
  }
  if(!text || off!=n) return false;
  std::sort(ranges.begin(),ranges.end(),[](auto a,auto b){return a.addr<b.addr;});
  uint64_t end=addr;
  for(auto r:ranges){if(r.addr<end)return false;end=r.addr+r.size;}
  out.insert(out.end(),ranges.begin(),ranges.end());
  return true;
}
}
