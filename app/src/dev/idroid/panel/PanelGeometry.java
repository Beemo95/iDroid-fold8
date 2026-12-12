// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

/** Geometry of a guest panel for one boot; no dependency on Android for unit tests. */
final class PanelGeometry {
    static final int MIN_DIM = 320, MAX_DIM = 8192, DEFAULT_PPI = 460;
    final int width, height, ppi;

    private PanelGeometry(int width, int height, int ppi) {
        this.width = width;
        this.height = height;
        this.ppi = ppi;
    }

    /** The current iPhone firmware is portrait. Use the active display, not a model-name list. */
    static PanelGeometry portrait(int w, int h, float xdpi, float ydpi) {
        if (w < MIN_DIM || h < MIN_DIM || w > MAX_DIM || h > MAX_DIM) return null;
        float dpi = (xdpi + ydpi) / 2f;
        int ppi = Float.isFinite(dpi) && dpi >= 72f && dpi <= 1000f
                ? Math.round(dpi) : DEFAULT_PPI;
        return new PanelGeometry(Math.min(w, h) & ~1, Math.max(w, h) & ~1, ppi);
    }

    String modeSpec() { return width + "x" + height; }
    String panelSpec() { return modeSpec() + "@" + ppi; }
    float aspect() { return (float) width / height; }
}
