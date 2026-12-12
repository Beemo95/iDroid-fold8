// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../kernel/duo_mapping.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>

using namespace idroid::duo_mapping;
using idroid::duo_fixups::read_word;
using idroid::duo_fixups::write_word;
constexpr uint64_t base = 0x180000000ull, end = base + 0x100000;

int main() {
  const long p = sysconf(_SC_PAGESIZE);
  assert(p == 4096 || p == 16384);
  const auto page = static_cast<size_t>(p);
  std::vector<uint8_t> raw(page*3);
  write_word(raw.data(), 0x200);
  write_word(raw.data()+page, (uint64_t{1}<<63) | 0x400);
  auto* slide = raw.data()+page*2;
  slide[0] = 5;
  slide[4] = static_cast<uint8_t>(page);
  slide[5] = static_cast<uint8_t>(page >> 8);
  slide[8] = 1;
  write_word(slide+16, base);
  char path[] = "/tmp/idroid-map-XXXXXX";
  int writer = mkstemp(path);
  assert(writer >= 0);
  assert(write(writer,raw.data(),raw.size()) == static_cast<ssize_t>(raw.size()));
  int fd = open(path,O_RDONLY|O_CLOEXEC);
  assert(fd >= 0 && unlink(path) == 0);
  Spec plain{fd,base,page,0,page*2,26,5};
  Spec auth{fd,base+page,page,page,page*2,26,1};
  Spec no_slide{fd,base+page*2,page,page,0,0,1};
  Set set;
  assert(set.prepare({plain},base,end,nullptr,nullptr));
  assert(set.views().size() == 1 && set.views()[0].address() == base);
  assert(set.views()[0].init_prot() == 5 && read_word(set.views()[0].data()) == base+0x200);
  const auto* prior = set.views()[0].data();
  std::string detail;
  assert(!set.prepare({plain,auth},base,end,nullptr,nullptr,&detail));
  assert(detail.find("authenticated fixup needs signer")!=std::string::npos);
  assert(detail.find("fixupVA=")!=std::string::npos);
  assert(set.views().size() == 1 && set.views()[0].data() == prior);
  assert(read_word(prior) == base+0x200);
  auto invalid = plain;
  invalid.fd = writer;
  assert(!set.prepare({invalid},base,end,nullptr,nullptr));
  invalid = plain; invalid.file_offset = 1;
  assert(!set.prepare({invalid},base,end,nullptr,nullptr));
  invalid = plain; invalid.size = page*4;
  assert(!set.prepare({invalid},base,end,nullptr,nullptr));
  invalid = plain; invalid.init_prot = 7;
  assert(!set.prepare({invalid},base,end,nullptr,nullptr));
  invalid = plain; invalid.slide_offset = raw.size();
  assert(!set.prepare({invalid},base,end,nullptr,nullptr));
  assert(!set.prepare({plain,plain},base,end,nullptr,nullptr));
  assert(set.views()[0].data() == prior);
  assert(set.prepare({no_slide,plain},base,end,nullptr,nullptr));
  assert(set.views().size() == 2 && set.views()[0].address() == base);
  assert(read_word(set.views()[0].data()) == base+0x200);
  assert(read_word(set.views()[1].data()) == ((uint64_t{1}<<63)|0x400));
  std::vector<uint8_t> check(raw.size());
  assert(pread(fd,check.data(),check.size(),0) == static_cast<ssize_t>(check.size()));
  assert(check == raw);
  // Ordinary fixup policy never changes the permitted mapping interval.
  auto outside = no_slide; outside.address=end;
  assert(!set.prepare({outside},base,end,nullptr,nullptr,&detail,end+page));
  close(fd); close(writer);
  assert(read_word(set.views()[0].data()) == base+0x200);
  set.clear();
  assert(set.views().empty());
  std::puts("duo_mapping_test PASS");
}
