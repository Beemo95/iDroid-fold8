// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.nio.ByteBuffer;

public final class FoldDisplayStateTest {
    private static void check(boolean condition) { if (!condition) throw new AssertionError(); }
    public static void main(String[] args) {
        FoldDisplayState state = new FoldDisplayState();
        check(state.update(0, 0, 0) == null);
        check(state.update(-1, 1080, 2520) == null);
        FoldDisplayState.Snapshot cover = state.update(0, 1080, 2520);
        check(cover != null && cover.candidate == FoldDisplayState.COVER);
        check(state.update(0, 2520, 1080) == null);
        FoldDisplayState.Snapshot inner = state.update(0, 2176, 1856);
        check(inner != null && inner.candidate == FoldDisplayState.INNER);
        check(state.update(0, 1856, 2176) == null);
        check(state.update(0, 0, 2176) == null && state.current() == inner);
        check(state.update(0, 9000, 2176) == null && state.current() == inner);
        check(state.update(2, 1856, 2176) != null);
        check(state.update(2, 1080, 2520).candidate == FoldDisplayState.COVER);
        check(state.update(2, 1080, 2520) == null);
        check(state.update(2, 1400, 2000).candidate == FoldDisplayState.UNKNOWN);
        check(FoldDisplayState.classify(600, 1000) == FoldDisplayState.COVER);
        check(FoldDisplayState.classify(601, 1000) == FoldDisplayState.UNKNOWN);
        check(FoldDisplayState.classify(749, 1000) == FoldDisplayState.UNKNOWN);
        check(FoldDisplayState.classify(750, 1000) == FoldDisplayState.INNER);
        ByteBuffer wire = inner.packet();
        check(wire.position() == 20);
        wire.flip();
        check(wire.getInt() == 0x44464449 && wire.getInt() == 0 && wire.getInt() == 1856
                && wire.getInt() == 2176 && wire.getInt() == 2 && !wire.hasRemaining());
        System.out.println("FoldDisplayStateTest PASS");
    }
}
