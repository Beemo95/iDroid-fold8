// SPDX-License-Identifier: GPL-3.0-or-later
#include "duo_pac.h"
#if defined(__aarch64__) && defined(__linux__)
#include <sys/auxv.h>
#include <sys/prctl.h>
extern "C" uint64_t duo_sign_ia(uint64_t, uint64_t);
extern "C" uint64_t duo_sign_da(uint64_t, uint64_t);
extern "C" uint64_t duo_auth_ia(uint64_t, uint64_t);
extern "C" uint64_t duo_auth_da(uint64_t, uint64_t);
#endif

namespace idroid::duo_pac {
bool available() {
#if defined(__aarch64__) && defined(__linux__)
  constexpr unsigned long hwcap_paca = 1ul << 30;
  constexpr int get_enabled_keys = 61;
  constexpr int required = (1 << 0) | (1 << 2); // IA and DA
  if (!(getauxval(AT_HWCAP) & hwcap_paca)) return false;
  const int keys = prctl(get_enabled_keys, 0ul, 0ul, 0ul, 0ul);
  if (keys < 0 || (keys & required) != required) return false;
  // Verify native sign/auth round trips. Multiple modifiers avoid treating a
  // coincidentally unchanged signature as evidence that the key is disabled.
  constexpr uint64_t target = 0x180001000ull;
  bool ia_changed = false, da_changed = false;
  for (uint64_t m = 0; m < 16; ++m) {
    const auto ia = duo_sign_ia(target, m), da = duo_sign_da(target, m);
    if (duo_auth_ia(ia, m) != target || duo_auth_da(da, m) != target) return false;
    ia_changed |= ia != target;
    da_changed |= da != target;
  }
  return ia_changed && da_changed;
#else
  return false;
#endif
}
bool sign(void*, const duo_fixups::Pointer& p, uint64_t storage, uint64_t& result) {
#if defined(__aarch64__) && defined(__linux__)
  if (!p.authenticated || p.target >= (uint64_t{1} << 48) ||
      storage >= (uint64_t{1} << 48) || storage % 8) return false;
  const auto m = modifier(p, storage);
  result = p.data_key ? duo_sign_da(p.target, m) : duo_sign_ia(p.target, m);
  return true;
#else
  (void)p; (void)storage; (void)result;
  return false;
#endif
}
}
