// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

public final class DuoFormatLogTest {
    public static void main(String[] args) throws Exception {
        int checks = 0;
        for (boolean duo : new boolean[]{false, true})
            for (boolean optIn : new boolean[]{false, true})
                for (boolean inherited : new boolean[]{false, true}) {
                    String check = duo && optIn ? "test \"$IDROID_DUO_FORMAT_OPEN_TRACE\" = 1"
                            : "test -z \"${IDROID_DUO_FORMAT_OPEN_TRACE+x}\"";
                    ProcessBuilder child = new ProcessBuilder("/bin/sh", "-c", check);
                    if (inherited) child.environment().put(DuoFormatLog.FLAG, "1");
                    else child.environment().remove(DuoFormatLog.FLAG);
                    DuoFormatLog.configure(child, duo, optIn);
                    if (child.start().waitFor() != 0) throw new AssertionError();
                    ++checks;
                }
        System.out.println("DuoFormatLogTest PASS: " + checks);
    }
}
