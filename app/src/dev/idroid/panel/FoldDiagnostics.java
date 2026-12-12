// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.content.Context;
import android.hardware.Sensor;
import android.hardware.SensorManager;
import android.hardware.display.DisplayManager;
import android.os.Build;
import android.view.Display;

import java.io.File;
import java.util.Arrays;
import java.util.Date;

/** Explicit, read-only diagnostic; no firmware install, boot, network or key resets. */
final class FoldDiagnostics {
    private FoldDiagnostics() {}

    static String collect(Context c) {
        StringBuilder s = new StringBuilder("Fold8/Duo diagnostic v1\n");
        s.append("Collected: ").append(new Date()).append('\n');
        s.append(SettingsActivity.device(c)).append('\n');
        s.append("ABI: ").append(Arrays.toString(Build.SUPPORTED_ABIS)).append('\n');
        s.append("Guest selection: ").append(Device.current(c).model).append('\n');
        s.append("Native panel setting: ").append(PanelConfig.enabled(c)).append('\n');
        s.append("Duo GPU requested mode (0=CPU, 1=apps, 2=compositor): ").append(Gpu.duoMode(c)).append('\n');
        DisplayManager dm = c.getSystemService(DisplayManager.class);
        if (dm != null) for (Display display : dm.getDisplays()) {
            Display.Mode m = display.getMode();
            s.append("Display ").append(display.getDisplayId())
                    .append(" state=").append(display.getState())
                    .append(" rotation=").append(display.getRotation());
            if (m != null) s.append(" mode=").append(m.getPhysicalWidth()).append('x')
                    .append(m.getPhysicalHeight()).append('@').append(m.getRefreshRate());
            s.append('\n');
        }
        PanelGeometry g = PanelConfig.currentDisplay(c);
        s.append("Active portrait geometry: ").append(g == null ? "unavailable" : g.panelSpec()).append('\n');
        SensorManager sm = c.getSystemService(SensorManager.class);
        s.append("Hinge sensor exposed: ").append(Build.VERSION.SDK_INT >= 30 && sm != null
                && sm.getDefaultSensor(Sensor.TYPE_HINGE_ANGLE) != null).append('\n');
        File libs = new File(c.getApplicationInfo().nativeLibraryDir);
        File scratch = c.getCacheDir();
        String kernel = new File(libs, "libikernel.so").getPath();
        s.append("\n=== Native scalar CPA / PAuth_LR ===\n")
                .append(DiagnosticCommand.run(scratch, 90000, new File(libs, "libduoprobe.so").getPath()));
        s.append("\n=== Native IA/DA PAC ===\n")
                .append(DiagnosticCommand.run(scratch, 15000, kernel, "--duo-pac-check"));
        s.append("\n=== Native PAC fork/thread domain ===\n")
                .append(DiagnosticCommand.run(scratch, 20000, kernel, "--duo-pac-lifecycle-check"));
        s.append("\nDuo firmware cache staging and guest boot are not exercised by these probes.\n");
        return s.toString();
    }
}
