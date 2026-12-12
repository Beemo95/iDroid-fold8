// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.content.Context;
import android.hardware.display.DisplayManager;
import android.os.Handler;
import android.os.Looper;
import android.view.Display;
import android.util.Log;

/**
 * Observe the active Android display without restarting the iPhone guest.
 * The display mode, not a hinge angle or a Xiaomi-specific model ID, determines
 * when the host has changed panels. All callbacks run on the UI thread.
 */
final class FoldController implements DisplayManager.DisplayListener {
    private final DisplayManager displays;
    private final Runnable changed;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final FoldDisplayState state = new FoldDisplayState();
    private boolean running;

    FoldController(Context context, Runnable changed) {
        displays = context.getSystemService(DisplayManager.class);
        this.changed = changed;
    }

    void start() {
        if (running || displays == null) return;
        running = true;
        displays.registerDisplayListener(this, main);
        refresh();
    }

    void stop() {
        if (!running) return;
        running = false;
        displays.unregisterDisplayListener(this);
    }

    void refresh() {
        if (!running) return;
        Display display = displays.getDisplay(Display.DEFAULT_DISPLAY);
        Display.Mode mode = display == null ? null : display.getMode();
        if (mode == null) return;
        int width = mode.getPhysicalWidth(), height = mode.getPhysicalHeight();
        if (state.update(width, height)) {
            Log.i("iDroidFold", "Host display mode changed: " + width + "x" + height);
            changed.run();
        }
    }

    @Override public void onDisplayAdded(int id) { refresh(); }
    @Override public void onDisplayRemoved(int id) { refresh(); }
    @Override public void onDisplayChanged(int id) {
        if (id == Display.DEFAULT_DISPLAY) refresh();
    }
}
