// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

public final class PanelGeometryTest {
    private static void check(boolean ok) { if (!ok) throw new AssertionError(); }
    public static void main(String[] args) {
        PanelGeometry cover = PanelGeometry.portrait(1080, 2520, 420, 420);
        check(cover != null && cover.panelSpec().equals("1080x2520@420"));
        PanelGeometry inner = PanelGeometry.portrait(2177, 1857, 370, 372);
        check(inner != null && inner.panelSpec().equals("1856x2176@371"));
        check(PanelGeometry.portrait(0, 2520, 400, 400) == null);
        check(PanelGeometry.portrait(8193, 1000, 400, 400) == null);
        check(PanelGeometry.portrait(1000, 2000, Float.NaN, 400).ppi == 460);
        check(PanelGeometry.portrait(1000, 2000, 0, 0).ppi == 460);
        check(cover.aspect() < inner.aspect());
        System.out.println("PanelGeometryTest PASS");
    }
}
