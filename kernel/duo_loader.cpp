// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_loader.h"
#include "vm.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <cstdio>
#include <fcntl.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

namespace idroid::duo_loader {
namespace {
using duo_fixups::read_u32;
using duo_fixups::read_word;
using duo_mapping::Spec;
constexpr char name[] = "dyld_shared_cache_arm64e_x1";
constexpr std::array<uint8_t,16> uuid = {
    0xfc,0x6d,0x6d,0x51,0x39,0x13,0x3c,0x87,0x9f,0x9d,0xaf,0xf2,0xaf,0xe3,0xe9,0x36};
struct Fds {
  std::vector<int> values;
  ~Fds() { for (int fd : values) close(fd); }
  int add(int fd) { if (fd >= 0) values.push_back(fd); return fd; }
};

bool read(int fd, uint64_t length, uint64_t off, void* data, size_t n) {
  if (off > length || n > length-off) return false;
  auto* b = static_cast<uint8_t*>(data);
  while (n) {
    ssize_t k = pread(fd,b,n,static_cast<off_t>(off));
    if (k < 0 && errno == EINTR) continue;
    if (k <= 0) return false;
    b += k; n -= static_cast<size_t>(k); off += static_cast<uint64_t>(k);
  }
  return true;
}
bool file_size(int fd, uint64_t& n) {
  struct stat st{};
  if (fd < 0 || fstat(fd,&st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0) return false;
  n = static_cast<uint64_t>(st.st_size);
  return true;
}
bool header(int fd,uint64_t n,std::array<uint8_t,512>& h) {
  return read(fd,n,0,h.data(),h.size()) &&
         memcmp(h.data(),"dyld_v1",7)==0 && read_u32(h.data()+16)>=0x200;
}
bool suffix(const char* s,size_t n) {
  if (n < 2 || s[0]!='.') return false;
  size_t i=1;
  while (i<n && s[i]>='0' && s[i]<='9') ++i;
  if (i==1) return false;
  if (i==n) return true;
  if (n-i<6 || memcmp(s+i,".dyld",5)!=0) return false;
  for (i+=5;i<n;++i) if (s[i]<'a'||s[i]>'z') return false;
  return true;
}
bool collect(int fd,uint64_t n,const std::array<uint8_t,512>& h,
             const Info& info,std::vector<Spec>& specs,uint64_t& low) {
  const auto* b=h.data();
  uint64_t off=read_u32(b+16), count=read_u32(b+20);
  if (!count||count>4096||count>4096-specs.size()||off>n||count>(n-off)/32) return false;
  const size_t first=specs.size();
  std::vector<uint32_t> max;
  low=info.end;
  for (uint64_t i=0;i<count;++i) {
    uint8_t m[32];
    if (!read(fd,n,off+i*32,m,sizeof m)) return false;
    Spec s{fd,read_word(m),read_word(m+8),read_word(m+16),0,0,read_u32(m+28)};
    uint32_t mp=read_u32(m+24);
    if (!s.size||s.address<info.base||s.address>=info.end||s.size>info.end-s.address||
        s.file_offset>n||s.size>n-s.file_offset||mp&~7u||s.init_prot&~mp||
        (s.init_prot&6u)==6u||s.address%vm::kPage||s.size%vm::kPage||s.file_offset%vm::kPage)
      return false;
    low=std::min(low,s.address);
    specs.push_back(s); max.push_back(mp);
  }
  off=read_u32(b+0x138); uint64_t slides=read_u32(b+0x13c);
  if (!slides) return true;
  if (!off||slides!=count||off>n||slides>(n-off)/56) return false;
  std::vector<bool> seen(static_cast<size_t>(count));
  for (uint64_t i=0;i<slides;++i) {
    uint8_t m[56];
    if (!read(fd,n,off+i*56,m,sizeof m)) return false;
    size_t j=0;
    for (;j<count;++j) {
      auto& s=specs[first+j];
      if (s.address!=read_word(m)||s.size!=read_word(m+8)||s.file_offset!=read_word(m+16)||
          max[j]!=read_u32(m+48)||s.init_prot!=read_u32(m+52)) continue;
      if (seen[j]) return false;
      seen[j]=true;
      s.slide_offset=read_word(m+24); s.slide_size=read_word(m+32);
      if (s.slide_offset>n||s.slide_size>n-s.slide_offset||
          (s.slide_size==0&&s.slide_offset!=0)) return false;
      break;
    }
    if (j==count) return false;
  }
  return true;
}
const Spec* containing(const std::vector<Spec>& specs,uint64_t addr,uint64_t size) {
  for (const auto& s:specs)
    if (addr>=s.address && addr-s.address<s.size && size<=s.size-(addr-s.address)) return &s;
  return nullptr;
}
}

bool prepare(const char* directory,duo_mapping::Set& out,Info& info,
             duo_fixups::Sign signer,void* context,std::string& error,bool runtime_tls) {
  auto fail=[&](const char* why){error=why;return false;};
  if (!directory||!*directory) return fail("missing cache directory");
  Fds fds;
  int dir=fds.add(open(directory,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW));
  if (dir<0) return fail("cannot open cache directory");
  auto open_file=[&](const std::string& s){return fds.add(openat(dir,s.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));};
  int main=open_file(name);
  uint64_t n=0;
  std::array<uint8_t,512> h{};
  if (!file_size(main,n)||!header(main,n,h)||memcmp(h.data()+0x58,uuid.data(),uuid.size())!=0)
    return fail("invalid pinned x1 main header or UUID");
  Info next;
  struct stat main_stat{};
  if (fstat(main, &main_stat) != 0) return fail("cannot read main cache identity");
  next.host_dev = static_cast<uint64_t>(main_stat.st_dev);
  next.inode = static_cast<uint64_t>(main_stat.st_ino);
  memcpy(next.uuid, h.data()+0x58, sizeof next.uuid);
  next.base=read_word(h.data()+0xe0);
  uint64_t size=read_word(h.data()+0xe8);
  if (!size||!vm::range_in_guest(next.base,size)||next.base%vm::kPage||size%vm::kPage)
    return fail("invalid shared region");
  next.end=next.base+size;
  next.mh=read_word(h.data()+0x78); next.entry=read_word(h.data()+0x80);
  uint64_t dyn=read_word(h.data()+0x1f0);
  next.dynamic_size=read_word(h.data()+0x1f8);
  if (dyn||next.dynamic_size) {
    if (!dyn||!next.dynamic_size||dyn>=size||next.dynamic_size>size-dyn||
        dyn%vm::kPage||next.dynamic_size%vm::kPage) return fail("invalid dynamic region");
    next.dynamic_address=next.base+dyn;
  }
  std::vector<Spec> specs;
  uint64_t low=0;
  if (!collect(main,n,h,next,specs,low)||low!=next.base) return fail("invalid main mappings");
  uint64_t off=read_u32(h.data()+0x188), count=read_u32(h.data()+0x18c);
  if (!off||!count||count>256||off>n||count>(n-off)/56) return fail("invalid subcache catalog");
  std::set<std::string> names;
  for (uint64_t i=0;i<count;++i) {
    uint8_t row[56];
    if (!read(main,n,off+i*56,row,sizeof row)) return fail("short subcache catalog");
    const auto* s=reinterpret_cast<const char*>(row+24);
    const auto* z=static_cast<const char*>(memchr(s,0,32));
    if (!z||!suffix(s,static_cast<size_t>(z-s))) return fail("invalid subcache suffix");
    std::string file=std::string(name)+std::string(s,z);
    if (!names.insert(file).second) return fail("duplicate subcache");
    int fd=open_file(file);
    uint64_t len=0, delta=read_word(row+16);
    std::array<uint8_t,512> sub{};
    if (delta>=size||!file_size(fd,len)||!header(fd,len,sub)||memcmp(sub.data()+0x58,row,16)!=0||
        !collect(fd,len,sub,next,specs,low)||low!=next.base+delta) return fail("invalid subcache identity or mappings");
  }
  for (const auto& s:specs)
    if (next.dynamic_size && s.address<next.dynamic_address+next.dynamic_size &&
        next.dynamic_address<s.address+s.size) return fail("dynamic region overlaps cache");
  const Spec* mh=containing(specs,next.mh,32);
  const Spec* entry=containing(specs,next.entry,4);
  uint8_t magic[8];
  uint64_t filelen=0;
  if (!mh||!entry||!(mh->init_prot&1)||!(entry->init_prot&4)||next.entry%4||
      !file_size(mh->fd,filelen)||!read(mh->fd,filelen,mh->file_offset+next.mh-mh->address,magic,8)||
      read_u32(magic)!=0xfeedfacf||read_u32(magic+4)!=0x0100000c) return fail("invalid dyld Mach-O or entry");
  next.files=names.size()+1; next.mappings=specs.size();
  std::vector<duo_cache_text::Range> code;
  if(runtime_tls) {
    const uint64_t table=read_word(h.data()+0x88), rows=read_word(h.data()+0x90);
    if(!table || !rows || rows>65536 || table>n || rows>(n-table)/32)
      return fail("invalid image text catalog");
    std::set<uint64_t> images;
    std::string why;
    auto collect_image=[&](uint64_t addr,uint64_t text_size,bool dyld) {
      const Spec* s=containing(specs,addr,text_size);
      uint64_t len=0;
      uint8_t head[32];
      if(!s || !(s->init_prot&4) || text_size<32 || !file_size(s->fd,len)) {
        why="image not wholly in a file-backed executable mapping"; return false;
      }
      const uint64_t offset=s->file_offset+addr-s->address;
      if(!read(s->fd,len,offset,head,32)) {why="cannot read image header"; return false;}
      const uint64_t bytes=32ull+read_u32(head+20);
      if(bytes>text_size || bytes>4u*1024*1024+32) {why="image commands exceed catalog extent or parser bound"; return false;}
      std::vector<uint8_t> commands(bytes);
      if(!read(s->fd,len,offset,commands.data(),commands.size())) {why="cannot read image load commands"; return false;}
      return duo_cache_text::collect(commands.data(),commands.size(),addr,text_size,dyld,code,&why);
    };
    for(uint64_t i=0;i<rows;++i) {
      uint8_t row[32];
      if(!read(main,n,table+i*32,row,32)) return fail("short image text catalog");
      const uint64_t addr=read_word(row+16), size=read_u32(row+24);
      if(!images.insert(addr).second) why="duplicate image address";
      else if(collect_image(addr,size,addr==next.mh)) continue;
      char detail[160];
      snprintf(detail,sizeof detail,"invalid cache image instruction sections: row=%llu addr=%#llx size=%#llx pathOffset=%#x: ",
               (unsigned long long)i,(unsigned long long)addr,(unsigned long long)size,read_u32(row+28));
      error=std::string(detail)+why;
      return false;
    }
    if(!images.count(next.mh) &&
        !collect_image(next.mh,mh->size-(next.mh-mh->address),true))
      {error="invalid in-cache dyld instruction sections: "+why; return false;}
    if(code.empty()) return fail("no cache instruction sections");
    std::sort(code.begin(),code.end(),[](auto a,auto b){return a.addr<b.addr;});
  }
  duo_mapping::Set staged;
  std::string staging_error;
  if (!staged.prepare(specs,next.base,next.end,signer,context,&staging_error,vm::kGuestHi)) {
    error="private cache staging failed: "+staging_error;
    return false;
  }
  if(runtime_tls && !staged.rewrite_tls(code,next.tls_words))
    return fail("cache TLS rewriting failed");
  out=std::move(staged);
  info=next; error.clear(); return true;
}
}
