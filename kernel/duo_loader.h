// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "duo_mapping.h"
#include <string>

namespace idroid::duo_loader {
struct Info {
  uint64_t base = 0, end = 0, mh = 0, entry = 0;
  uint64_t dynamic_address = 0, dynamic_size = 0;
  size_t files = 0, mappings = 0, tls_words = 0;
  uint64_t host_dev = 0, inode = 0;
  uint8_t uuid[16] = {};
};

// Read the pinned x1 cache catalog and stage its file-backed mappings.
// Does not install mappings in guest VM, execute dyld, or alter the source files.
// Failure leaves both output arguments unchanged. No signer means authenticated
// fixups fail; callers must never treat this as a bootable guest.
bool prepare(const char* directory, duo_mapping::Set& out, Info& info,
             duo_fixups::Sign signer, void* context, std::string& error, bool runtime_tls = false);

// Only during exclusive guest initialization after vm::reserve_all().
// Transfers staged mappings to the VM allocator; does not execute dyld.
bool install_in_reserved_guest(duo_mapping::Set& staged, std::string* error=nullptr);
}
