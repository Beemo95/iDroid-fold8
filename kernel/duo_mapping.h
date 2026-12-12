// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "duo_fixups.h"
#include "duo_cache_text.h"
#include <vector>

namespace idroid::duo_mapping {

// fd is borrowed for prepare() only. All offsets refer to that same cache file.
struct Spec {
  int fd;
  uint64_t address, size, file_offset, slide_offset, slide_size;
  uint32_t init_prot;
};

// Owns a read-only, non-executable staging mapping at an arbitrary host address.
// address and init_prot describe its eventual guest placement, not this staging view.
class View {
 public:
  View() = default;
  ~View();
  View(const View&) = delete;
  View& operator=(const View&) = delete;
  View(View&& other) noexcept;
  View& operator=(View&& other) noexcept;
  const uint8_t* data() const { return data_; }
  uint64_t address() const { return address_; }
  size_t size() const { return size_; }
  uint32_t init_prot() const { return init_prot_; }

 private:
  friend class Set;
  void clear();
  uint8_t* data_ = nullptr;
  uint64_t address_ = 0;
  size_t size_ = 0;
  uint32_t init_prot_ = 0;
};

// Callbacks refer to an already reserved VM range. Installation must run before
// guest threads start, with exclusive ownership of this range and allocator.
struct Reservation {
  uint64_t begin, end;
  bool (*is_free)(void*, uint64_t, size_t);
  void (*mark_used)(void*, uint64_t, size_t);
  void* context;
};

class Set {
 public:
  // The full batch is validated and staged before replacing the previous views.
  // Failure discards every new mapping, leaving the previous batch unchanged.
  // Input files must not be concurrently modified or truncated by another process.
  bool prepare(const std::vector<Spec>& specs, uint64_t base, uint64_t end,
               duo_fixups::Sign signer, void* context, std::string* error=nullptr,
               uint64_t plain_target_end=0);
  // Move private views into free reserved addresses; consume views on success
  // or after a failed move. Preflight failure leaves the staged set intact.
  bool install_reserved(const Reservation& reservation, std::string* error=nullptr);
  // Modifies only private staged executable views. Discard set on failure.
  bool rewrite_tls(const std::vector<duo_cache_text::Range>& ranges, size_t& hits);
  const std::vector<View>& views() const { return views_; }
  void clear() { views_.clear(); }

 private:
  std::vector<View> views_;
};

}  // namespace idroid::duo_mapping
