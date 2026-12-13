// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <cerrno>
#include <string_view>

#include "gen/trap_names.inc"

namespace idroid::formatter_trace {

inline bool enabled(bool load_log, std::string_view exe) {
  return load_log && (exe == "/System/Library/Filesystems/apfs.fs/newfs_apfs" ||
                      exe == "/sbin/newfs_apfs");
}

enum class Stage : unsigned { none, active, open, descriptor, block_size, physical_size, count, other_disk, write };

inline Stage operation(int n, const uint64_t* args) {
  using namespace idroid::gen;
  switch (n) {
    case B_write: case B_write_nocancel: case B_writev: case B_writev_nocancel:
    case B_pwrite: case B_pwrite_nocancel: case B_pwritev: case B_pwritev_nocancel:
    case B_guarded_write_np: case B_guarded_writev_np: case B_guarded_pwrite_np:
      return Stage::write;
    case B_ioctl:
      switch (static_cast<uint32_t>(args[1])) {
        case 0x40046418u: return Stage::block_size;
        case 0x4004644du: return Stage::physical_size;
        case 0x40086419u: return Stage::count;
        default: return (args[1] & 0xff00) == ('d' << 8) ? Stage::other_disk : Stage::none;
      }
    default: return Stage::none;
  }
}

// One formatter per subprocess. No locks, allocation, user data or guest pointers.
struct Trace {
  std::atomic<unsigned> seen{0};
  static_assert(std::atomic<unsigned>::is_always_lock_free);

  bool first(Stage stage) {
    return !(seen.fetch_or(1u << unsigned(stage), std::memory_order_relaxed) & (1u << unsigned(stage)));
  }

  template<class Target, class Call, class Report>
  auto run(Stage stage, Target target, Call call, Report report) {
    if (stage == Stage::none || (seen.load(std::memory_order_relaxed) & (1u << unsigned(stage))))
      return call();
    const int saved = errno;
    const bool trace = target() && first(stage);
    if (trace) report(false, 0, 0);
    errno = saved;
    auto result = call();
    const int after = errno;
    if (trace) report(true, result.err, result.v0);
    errno = after;
    return result;
  }
};

}  // namespace idroid::formatter_trace
