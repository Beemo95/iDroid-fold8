// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.app.Activity;
import android.hardware.display.DisplayManager;
import android.os.Handler;
import android.os.Looper;
import android.view.Display;
import android.view.View;
import android.util.Log;

/** Observe the Activity's actual display; no guest restart or model-name whitelist. */
final class FoldController implements DisplayManager.DisplayListener {
    interface Listener {
        void sample(FoldDisplayState.Snapshot snapshot, boolean transition);
    }

    private final Activity activity;
    private final View anchor;
    private final DisplayManager displays;
    private final Listener listener;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final FoldDisplayState state = new FoldDisplayState();
    private boolean running, needsPublish;

    FoldController(Activity activity, View anchor, Listener listener) {
        this.activity = activity;
        this.anchor = anchor;
        displays = activity.getSystemService(DisplayManager.class);
        this.listener = listener;
    }

    void start() {
        if (running || displays == null) return;
        running = true;
        displays.registerDisplayListener(this, main);
        needsPublish = true;
        refresh();
    }

    void stop() {
        if (!running) return;
        running = false;
        displays.unregisterDisplayListener(this);
    }

    @SuppressWarnings("deprecation")
    void refresh() {
        if (!running) return;
        Display display = anchor.getDisplay();
        if (display == null) display = activity.getWindowManager().getDefaultDisplay();
        if (display == null || !display.isValid() || display.getState() == Display.STATE_OFF) return;
        Display.Mode mode = display.getMode();
        if (mode == null || display.getDisplayId() < 0 ||
                Math.min(mode.getPhysicalWidth(), mode.getPhysicalHeight()) < 320 ||
                Math.max(mode.getPhysicalWidth(), mode.getPhysicalHeight()) > 8192) return;
        boolean known = state.current() != null;
        FoldDisplayState.Snapshot sample = state.update(display.getDisplayId(),
                mode.getPhysicalWidth(), mode.getPhysicalHeight());
        if (sample != null) {
            needsPublish = false;
            Log.i("iDroidFold", "Host display " + (known ? "transition: " : "initial: ") + sample);
            listener.sample(sample, known);
        } else if (needsPublish && state.current() != null) {
            needsPublish = false;
            listener.sample(state.current(), false);
        }
    }

    @Override public void onDisplayAdded(int id) { refresh(); }
    @Override public void onDisplayRemoved(int id) { refresh(); }
    @Override public void onDisplayChanged(int id) { refresh(); }
}
