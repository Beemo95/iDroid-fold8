// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

public final class DuoFrameStateTest {
    private static void require(boolean ok) { if (!ok) throw new AssertionError(); }
    public static void main(String[] args) {
        DuoFrameState s = new DuoFrameState();
        require(!s.visible() && !s.frame());
        s.connection(true);
        require(!s.visible());
        require(s.frame() && s.visible());
        require(!s.frame() && s.visible());
        s.connection(false);
        require(!s.visible() && !s.frame());
        s.connection(true);
        require(!s.visible() && s.frame());
        require(DuoFrameState.validSize(1398, 2034, 1398 * 2034 * 4));
        require(DuoFrameState.validSize(1878, 2670, 1878 * 2670 * 4));
        require(!DuoFrameState.validSize(1398, 2034, 4));
        require(!DuoFrameState.validSize(8193, 1, 8193 * 4));
        require(!DuoFrameState.validSize(Integer.MAX_VALUE, 2, 8));
        require(!DuoFrameState.validSize(0, 0, 0));
        require(s.accepts(0) && s.touchAllowed());
        require(s.select(2) && s.accepts(1) && !s.visible() && !s.touchAllowed());
        require(!s.accepts(0) && s.frame() && s.visible() && !s.touchAllowed());
        require(s.select(0) && !s.visible() && s.accepts(0));
        require(!s.select(1) && s.accepts(0));
        require(s.frame() && s.touchAllowed());
        System.out.println("DuoFrameStateTest PASS");
    }
}
