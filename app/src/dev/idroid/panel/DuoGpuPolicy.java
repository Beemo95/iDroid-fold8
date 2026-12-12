// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.util.Collections;
import java.util.List;

/** Experimental compatibility profile, not native V68 Metal feature parity. */
final class DuoGpuPolicy {
    private DuoGpuPolicy() { }

    static boolean useHost(boolean requested, boolean noGpu, boolean ready) {
        return requested && !noGpu && ready;
    }

    static void kernelOptions(List<String> options) {
        Collections.addAll(options, "--duo-gpu-apps", "--gpu-not", "backboardd",
                "--gpu-not", "SpringBoard", "--gpu-not", "cameracaptured",
                "--guest-env", "CA_DISABLE_ASYNCHRONOUS=1");
    }
}
