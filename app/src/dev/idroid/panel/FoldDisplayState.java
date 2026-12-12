// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

/** Physical display mode identity, independent of Android and device-specific pixel sizes. */
final class FoldDisplayState {
    private int shortSide, longSide;
    private boolean known;

    /** Rotation and refresh-rate changes alone are not a physical display transition. */
    boolean update(int width, int height) {
        if (width <= 0 || height <= 0) return false;
        int s = Math.min(width, height), l = Math.max(width, height);
        boolean changed = known && (shortSide != s || longSide != l);
        shortSide = s;
        longSide = l;
        known = true;
        return changed;
    }
}
