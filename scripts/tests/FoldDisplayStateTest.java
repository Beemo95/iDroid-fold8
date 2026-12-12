// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

public final class FoldDisplayStateTest {
    private static void check(boolean condition) { if (!condition) throw new AssertionError(); }
    public static void main(String[] args) {
        FoldDisplayState state = new FoldDisplayState();
        check(!state.update(0, 0));
        check(!state.update(1080, 2520));
        check(!state.update(2520, 1080));
        check(state.update(2176, 1856));
        check(!state.update(1856, 2176));
        check(!state.update(0, 2176));
        check(state.update(1080, 2520));
        check(!state.update(1080, 2520));
        System.out.println("FoldDisplayStateTest PASS");
    }
}
