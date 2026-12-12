// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.File;
import java.nio.file.Files;

public final class DiagnosticCommandTest {
    private static void check(boolean condition) {
        if (!condition) throw new AssertionError();
    }
    public static void main(String[] args) throws Exception {
        File dir = Files.createTempDirectory("duo-diagnostic-test").toFile();
        try {
            String ok = DiagnosticCommand.run(dir, 2000, "sh", "-c", "echo ready; echo stderr >&2; exit 7");
            check(ok.startsWith("exit=7\n") && ok.contains("ready") && ok.contains("stderr"));
            check(DiagnosticCommand.run(dir, 50, "sleep", "5").startsWith("TIMEOUT"));
            check(DiagnosticCommand.run(dir, 100, "/nonexistent-duo-probe").startsWith("ERROR"));
            String longLog = DiagnosticCommand.run(dir, 5000, "sh", "-c", "head -c 150000 /dev/zero | tr '\\000' x; echo end");
            check(longLog.contains("[output truncated to tail]") && longLog.contains("end") && longLog.length() < 132000);
            check(dir.list().length == 0);
            System.out.println("DiagnosticCommandTest PASS");
        } finally { dir.delete(); }
    }
}
