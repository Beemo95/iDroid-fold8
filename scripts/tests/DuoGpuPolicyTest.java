// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

public final class DuoGpuPolicyTest {
    public static void main(String[] args) {
        for (int mode = -1; mode <= 3; ++mode) {
            for (int i = 0; i < 4; ++i) {
                boolean noGpu = (i & 1) != 0, ready = (i & 2) != 0;
                if (DuoGpuPolicy.useHost(mode, noGpu, ready) != ((mode == 1 || mode == 2) && i == 2))
                    throw new AssertionError(mode + ":" + i);
            }
        }
        List<String> apps = new ArrayList<>();
        DuoGpuPolicy.kernelOptions(DuoGpuPolicy.APPS, apps);
        if (!apps.equals(Arrays.asList("--duo-gpu-apps", "--gpu-not", "backboardd",
                "--gpu-not", "SpringBoard", "--guest-env", "CA_DISABLE_ASYNCHRONOUS=1",
                "--gpu-not", "cameracaptured"))) throw new AssertionError(apps);
        List<String> compositor = new ArrayList<>();
        DuoGpuPolicy.kernelOptions(DuoGpuPolicy.COMPOSITOR, compositor);
        if (!compositor.equals(Arrays.asList("--duo-gpu-compositor", "--gpu-not", "cameracaptured")))
            throw new AssertionError(compositor);
        try {
            DuoGpuPolicy.kernelOptions(DuoGpuPolicy.CPU, compositor);
            throw new AssertionError("CPU host arguments accepted");
        } catch (IllegalArgumentException expected) { }
        System.out.println("DuoGpuPolicyTest PASS");
    }
}
