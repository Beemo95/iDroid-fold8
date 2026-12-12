// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.TimeUnit;

/** Run a bounded diagnostic without blocking the Android UI or collecting the guest filesystem. */
final class DiagnosticCommand {
    private static final int MAX_OUTPUT = 128 * 1024;
    private DiagnosticCommand() {}

    static String run(File scratch, long timeoutMs, String... command) {
        File output = null;
        Process process = null;
        try {
            output = File.createTempFile("duo-probe-", ".txt", scratch);
            process = new ProcessBuilder(command).redirectErrorStream(true).redirectOutput(output).start();
            process.getOutputStream().close();
            boolean ended = process.waitFor(timeoutMs, TimeUnit.MILLISECONDS);
            String status;
            if (ended) status = "exit=" + process.exitValue();
            else {
                process.destroyForcibly();
                process.waitFor(2, TimeUnit.SECONDS);
                status = "TIMEOUT (not proven)";
            }
            try (RandomAccessFile r = new RandomAccessFile(output, "r")) {
                long size = r.length();
                int n = (int) Math.min(size, MAX_OUTPUT);
                r.seek(size - n);
                byte[] data = new byte[n];
                r.readFully(data);
                return status + "\n" + (size > n ? "[output truncated to tail]\n" : "")
                        + new String(data, StandardCharsets.UTF_8) + "\n";
            }
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return "INTERRUPTED (not proven)\n";
        } catch (IOException | RuntimeException e) {
            return "ERROR (not proven): " + e.getClass().getSimpleName() + ": " + e.getMessage() + "\n";
        } finally {
            if (process != null && process.isAlive()) process.destroyForcibly();
            if (output != null) output.delete();
        }
    }
}
