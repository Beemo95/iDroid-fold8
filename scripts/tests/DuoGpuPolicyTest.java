// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

public final class DuoGpuPolicyTest {
    public static void main(String[] args) {
        for (int i = 0; i < 8; ++i) {
            boolean requested = (i & 1) != 0, noGpu = (i & 2) != 0, ready = (i & 4) != 0;
            if (DuoGpuPolicy.useHost(requested, noGpu, ready) != (i == 5)) throw new AssertionError(i);
        }
        List<String> options = new ArrayList<>(Arrays.asList("--gpu", "@socket"));
        DuoGpuPolicy.kernelOptions(options);
        if (!options.equals(Arrays.asList("--gpu", "@socket", "--duo-gpu-apps",
                "--gpu-not", "backboardd", "--gpu-not", "SpringBoard", "--gpu-not", "cameracaptured",
                "--guest-env", "CA_DISABLE_ASYNCHRONOUS=1"))) throw new AssertionError(options);
        System.out.println("DuoGpuPolicyTest PASS");
    }
}
