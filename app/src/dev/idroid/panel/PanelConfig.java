// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.content.Context;
import android.hardware.display.DisplayManager;
import android.util.DisplayMetrics;
import android.view.Display;

/** Opt-in display geometry for a fresh iPhone boot. Watch and stock defaults are untouched. */
final class PanelConfig {
    private static final String PREFS = "fold8-display", KEY = "native_panel";
    private PanelConfig() {}

    static boolean enabled(Context c) {
        return c.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getBoolean(KEY, false);
    }

    static boolean setEnabled(Context c, boolean enabled) {
        return c.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
                .putBoolean(KEY, enabled).commit();
    }

    @SuppressWarnings("deprecation")
    static PanelGeometry currentDisplay(Context c) {
        DisplayManager dm = c.getSystemService(DisplayManager.class);
        Display display = dm == null ? null : dm.getDisplay(Display.DEFAULT_DISPLAY);
        if (display == null) return null;
        Display.Mode mode = display.getMode();
        if (mode == null) return null;
        DisplayMetrics metrics = new DisplayMetrics();
        display.getRealMetrics(metrics);
        return PanelGeometry.portrait(mode.getPhysicalWidth(), mode.getPhysicalHeight(),
                metrics.xdpi, metrics.ydpi);
    }

    static PanelGeometry forBoot(Context c) {
        return Device.current(c) == Device.PHONE && enabled(c) ? currentDisplay(c) : null;
    }
}
