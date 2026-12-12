// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "loader.h"
#include <string>

namespace idroid::duo_runtime {
// Exclusive initialization after path::set_root and vm::reserve_all.
// On failure the caller MUST abandon/reset this guest VM. No dyld execution.
bool prepare(loader::SharedCache& cache, std::string& error);
}
