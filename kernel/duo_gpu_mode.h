// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace idroid::duo_gpu_mode {
// The camera stays excluded; compositor mode must not silently degrade to apps mode.
inline bool allowed(bool apps, bool compositor, bool host, bool record,
                    bool backboard_excluded, bool springboard_excluded, bool camera_excluded) {
  if (record || (apps && compositor) || host != (apps || compositor)) return false;
  if (!host) return true;
  return camera_excluded && (apps ? backboard_excluded && springboard_excluded
                                 : !backboard_excluded && !springboard_excluded);
}
}
