// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** Physical display samples, independent of Android and fixed device resolutions. */
final class FoldDisplayState {
    static final int UNKNOWN = 0, COVER = 1, INNER = 2;
    static final int MAGIC = 0x44464449; // IDFD

    static final class Snapshot {
        final int displayId, shortSide, longSide, candidate;

        Snapshot(int displayId, int shortSide, int longSide) {
            this.displayId = displayId;
            this.shortSide = shortSide;
            this.longSide = longSide;
            candidate = classify(shortSide, longSide);
        }

        ByteBuffer packet() {
            return ByteBuffer.allocate(20).order(ByteOrder.LITTLE_ENDIAN)
                    .putInt(MAGIC).putInt(displayId).putInt(shortSide).putInt(longSide).putInt(candidate);
        }

        @Override public String toString() {
            return "id=" + displayId + " mode=" + shortSide + "x" + longSide
                    + " candidate=" + (candidate == COVER ? "cover" : candidate == INNER ? "inner" : "unknown");
        }
    }

    private Snapshot current;

    // A Fold-style host has a tall cover and a near-square inner screen.
    // This is only a geometric candidate, not proof of hinge or guest display state.
    static int classify(int s, int l) {
        if (s < 320 || l < s || l > 8192) return UNKNOWN;
        if (s * 100 <= l * 60) return COVER;
        if (s * 100 >= l * 75) return INNER;
        return UNKNOWN;
    }

    Snapshot current() { return current; }

    /** Return a new sample, including the initial one, or null for duplicate/invalid modes. */
    Snapshot update(int id, int width, int height) {
        int s = Math.min(width, height), l = Math.max(width, height);
        if (id < 0 || s < 320 || l > 8192) return null;
        if (current != null && current.displayId == id && current.shortSide == s && current.longSide == l)
            return null;
        return current = new Snapshot(id, s, l);
    }
}
