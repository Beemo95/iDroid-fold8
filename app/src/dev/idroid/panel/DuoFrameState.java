// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

/** CPU scanout is evidence of a visible guest screen, not of Home Screen readiness. */
final class DuoFrameState {
    private boolean connected, received;
    private int selected; // cover initially

    boolean select(int candidate) {
        int next = candidate == 2 ? 1 : 0; // deterministic on reconnect
        if (next == selected) return false;
        selected = next;
        received = false;
        return true;
    }

    boolean accepts(int panel) { return selected == panel; }
    boolean touchAllowed() { return selected == 0 && visible(); }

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
