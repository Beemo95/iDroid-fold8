// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import android.app.Activity;
import android.hardware.display.DisplayManager;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.view.Display;
import android.view.View;
import android.util.Log;

/** Observe the Activity's actual display; no guest restart or model-name whitelist. */
final class FoldController implements DisplayManager.DisplayListener, SensorEventListener {
    interface Listener {
        void sample(FoldDisplayState.Snapshot snapshot, boolean transition);
        default void hinge(byte[] packet) {}
    }

    private final Activity activity;
    private final View anchor;
    private final DisplayManager displays;
    private final Listener listener;
    private final SensorManager sensors;
    private final boolean duo;
    private final DuoHingeState hinge = new DuoHingeState();
    private final Handler main = new Handler(Looper.getMainLooper());
    private final FoldDisplayState state = new FoldDisplayState();
    private boolean running, needsPublish;

    FoldController(Activity activity, View anchor, Listener listener) {
        this.activity = activity;
        this.anchor = anchor;
        displays = activity.getSystemService(DisplayManager.class);
        this.listener = listener;
        sensors = activity.getSystemService(SensorManager.class);
        duo = Device.current(activity) == Device.DUO;
    }

    void start() {
        if (running || displays == null) return;
        running = true;
        displays.registerDisplayListener(this, main);
        needsPublish = true;
        refresh();
        if (duo) {
            hinge.reset();
            listener.hinge(hinge.packet());
            boolean registered = false;
            if (Build.VERSION.SDK_INT >= 30 && sensors != null) {
                Sensor sensor = sensors.getDefaultSensor(Sensor.TYPE_HINGE_ANGLE);
                if (sensor != null)
                    registered = sensors.registerListener(this, sensor, SensorManager.SENSOR_DELAY_UI, main);
            }
            Log.i("iDroidFold", "Hinge sensor registered=" + registered);
        }
    }

    void stop() {
        if (!running) return;
        running = false;
        displays.unregisterDisplayListener(this);
        if (sensors != null) sensors.unregisterListener(this);
        hinge.reset();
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

    @Override public void onSensorChanged(SensorEvent event) {
        if (!running || !duo || event.values.length == 0 || !hinge.sample(event.values[0])) return;
        listener.hinge(hinge.packet());
    }

    @Override public void onAccuracyChanged(Sensor sensor, int accuracy) {}

    @Override public void onDisplayAdded(int id) { refresh(); }
    @Override public void onDisplayRemoved(int id) { refresh(); }
    @Override public void onDisplayChanged(int id) { refresh(); }
}
