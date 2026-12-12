// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_loader.h"
#include "vm.h"

namespace idroid::duo_loader {

bool install_in_reserved_guest(duo_mapping::Set& staged, std::string* error) {
  // Caller must have run vm::reserve_all() and must own guest initialization.
  // This is intentionally not called by the active legacy loader.
  const duo_mapping::Reservation reservation{
      vm::kGuestLo, vm::kGuestHi,
      [](void*, uint64_t addr, size_t size) {
        return addr % vm::kPage == 0 && size % vm::kPage == 0 &&
               vm::range_in_guest(addr, size) && vm::is_free(addr, size);
      },
      [](void*, uint64_t addr, size_t size) { vm::mark(addr, size, true); },
      nullptr};
  return staged.install_reserved(reservation,error);
}

}  // namespace idroid::duo_loader
