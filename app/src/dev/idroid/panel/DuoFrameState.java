// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

/** CPU scanout is evidence of a visible guest screen, not of Home Screen readiness. */
final class DuoFrameState {
    private boolean connected, received;

    // Caller serializes connection and frame events with the panel lock.
    void connection(boolean on) {
        connected = on;
        received = false;
    }

    boolean frame() {
        if (!connected) return false;
        boolean first = !received;
        received = true;
        return first;
    }

    boolean visible() {
        return connected && received;
    }

    static boolean validSize(int width, int height, int remaining) {
        return width > 0 && height > 0 && width <= 8192 && height <= 8192
                && (long) width * height * 4 == remaining;
    }
}
