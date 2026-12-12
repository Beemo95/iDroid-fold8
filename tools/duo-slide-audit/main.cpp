// SPDX-License-Identifier: GPL-3.0-or-later
// Offline, read-only: classify a reported fault or inspect one original v5 page.
// Page mode takes a raw mapping page and that mapping's slide table, not a live dump.
// TABLE_INDEX is relative to the mapping. SLOT_OFFSET is relative to the page.
// No guest execution, signing, or assertions about live memory.
#include "../../kernel/duo_fixups.h"
#include "../../kernel/vm.h"
#include <array>
#include <charconv>
#include <fstream>
#include <iostream>
#include <string_view>

using namespace idroid;
using namespace idroid::duo_fixups;

static bool number(std::string_view s, uint64_t& out) {
  const bool hex = s.starts_with("0x") || s.starts_with("0X");
  if (hex) s.remove_prefix(2);
  if (s.empty()) return false;
  auto r = std::from_chars(s.data(), s.data() + s.size(), out, hex ? 16 : 10);
  return r.ec == std::errc{} && r.ptr == s.data() + s.size();
}

static int error(const char* message) {
  std::cerr << message << '\n';
  return 2;
}

int main(int argc, char** argv) {
  uint64_t fault, base, end, index, slot;
  if ((argc != 2 && argc != 8) || !number(argv[1], fault))
    return error("usage: duo-slide-audit FAULT [BASE END_EXCLUSIVE PAGE_FILE V5_TABLE TABLE_INDEX SLOT_OFFSET]");
  // Ordinary values can add a top byte, but not change bits 55..0.
  constexpr uint64_t low56 = (uint64_t{1} << 56) - 1;
  const auto address = fault & low56;
  std::cout << "guest_range=" << (vm::in_guest(address) ? "inside" : "outside")
            << " ordinary_v5_direct=" << (vm::in_guest(address) ? "not_excluded" : "excluded")
            << " (range only, not proof of mapping)\n";
  if (argc == 2) return 0;
  if (!number(argv[2], base) || !number(argv[3], end) || !number(argv[6], index) ||
      !number(argv[7], slot) || end <= base || !vm::range_in_guest(base, end-base) ||
      base % vm::kPage || end % vm::kPage) return error("invalid region, table index or slot");
  std::ifstream page(argv[4], std::ios::binary | std::ios::ate);
  std::ifstream table(argv[5], std::ios::binary | std::ios::ate);
  const auto length = table.tellg();
  std::array<uint8_t, 24> h{};
  if (length < 24 || !table.seekg(0).read(reinterpret_cast<char*>(h.data()), h.size()) ||
      read_u32(h.data()) != 5) return error("missing or invalid v5 header");
  const auto size = read_u32(h.data()+4), count = read_u32(h.data()+8);
  const auto add = read_word(h.data()+16);
  if ((size != 4096 && size != 16384) || page.tellg() != std::streamoff(size) ||
      index >= count || count > (end-base)/size || count > (uint64_t(length)-24)/2 ||
      add >= end || slot % 8 || slot >= size) return error("invalid page/table bounds or slot");
  std::array<uint8_t, 16384> bytes{};
  uint8_t start[2];
  if (!table.seekg(24+2*index).read(reinterpret_cast<char*>(start), 2) ||
      !page.seekg(0).read(reinterpret_cast<char*>(bytes.data()), size)) return error("short read");
  const char* kind = "not_in_chain";
  size_t external = 0, matches = 0;
  size_t pos = start[0] | (size_t(start[1]) << 8);
  while (pos != 0xffff) {
    if (pos % 8 || pos > size-8) return error("invalid v5 chain offset");
    Pointer p{};
    if (!decode_at(read_word(bytes.data()+pos), add, base, end, p, vm::kGuestHi))
      return error("invalid v5 word");
    if (pos == slot) kind = p.authenticated ? "authenticated" :
        (p.target >= end ? "ordinary_external" : "ordinary_in_region");
    if (!p.authenticated) {
      external += p.target >= end;
      matches += (p.target | (uint64_t(p.high8) << 56)) == fault;
    }
    if (!p.next_bytes) break;
    pos += p.next_bytes;
  }
  std::cout << "slot=" << kind << " page_ordinary_external=" << external
            << " page_ordinary_exact_matches=" << matches << '\n';
}
