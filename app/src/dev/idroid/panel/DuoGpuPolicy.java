// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.util.Collections;
import java.util.List;

/** Experimental compatibility profile, not native V68 Metal feature parity. */
final class DuoGpuPolicy {
    static final int CPU = 0, APPS = 1, COMPOSITOR = 2;
    private DuoGpuPolicy() { }

    static int normalize(int mode) {
        return mode == APPS || mode == COMPOSITOR ? mode : CPU;
    }

    static boolean useHost(int mode, boolean noGpu, boolean ready) {
        return normalize(mode) != CPU && !noGpu && ready;
    }

    static void kernelOptions(int mode, List<String> options) {
        switch (normalize(mode)) {
            case APPS:
                Collections.addAll(options, "--duo-gpu-apps", "--gpu-not", "backboardd",
                        "--gpu-not", "SpringBoard", "--guest-env", "CA_DISABLE_ASYNCHRONOUS=1");
                break;
            case COMPOSITOR:
                options.add("--duo-gpu-compositor");
                break;
            default:
                throw new IllegalArgumentException("CPU mode has no GPU host options");
        }
        Collections.addAll(options, "--gpu-not", "cameracaptured");
    }
}
