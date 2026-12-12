// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
public final class DuoHingeStateTest {
    private static void check(boolean ok) { if (!ok) throw new AssertionError(); }
    public static void main(String[] args) {
        DuoHingeState s = new DuoHingeState();
        check(s.angle() == -1 && s.posture() == 0);
        check(!s.sample(Float.NaN) && !s.sample(-1) && !s.sample(181));
        check(s.sample(20) && s.posture() == 0);
        check(s.sample(30) && s.posture() == 2);
        check(s.sample(20) && s.posture() == 2);
        check(s.sample(15) && s.posture() == 1);
        check(s.sample(20) && s.posture() == 1 && !s.sample(20));
        check(s.sample(180) && s.posture() == 2);
        ByteBuffer b = ByteBuffer.wrap(s.packet()).order(ByteOrder.LITTLE_ENDIAN);
        check(b.getInt() == 0x48464449 && b.getInt() == 1 && b.getInt() == 180 &&
                b.getInt() == 2 && b.getInt() == 0 && !b.hasRemaining());
        s.reset();
        check(s.angle() == -1 && s.posture() == 0);
        System.out.println("DuoHingeStateTest PASS");
    }
}
