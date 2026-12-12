// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** Real sensor samples only; a missing sensor never becomes a fabricated 0/180 angle. */
final class DuoHingeState {
    static final int MAGIC = 0x48464449; // IDFH
    static final int UNKNOWN = 0, CLOSED = 1, OPEN = 2;
    private int angle = -1, posture = UNKNOWN;

    boolean sample(float value) {
        if (!Float.isFinite(value) || value < 0 || value > 180) return false;
        int next = Math.round(value);
        int nextPosture = next <= 15 ? CLOSED : next >= 30 ? OPEN : posture;
        if (next == angle && nextPosture == posture) return false;
        angle = next;
        posture = nextPosture;
        return true;
    }

    void reset() { angle = -1; posture = UNKNOWN; }
    int angle() { return angle; }
    int posture() { return posture; }

    byte[] packet() {
        return ByteBuffer.allocate(20).order(ByteOrder.LITTLE_ENDIAN)
                .putInt(MAGIC).putInt(1).putInt(angle).putInt(posture).putInt(0).array();
    }
}
