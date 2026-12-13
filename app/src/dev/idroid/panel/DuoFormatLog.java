// SPDX-License-Identifier: GPL-3.0-or-later
package dev.idroid.panel;

/** Private setting for future firmware preparation processes, never the running guest. */
final class DuoFormatLog {
    static final String PREFS = "duo-format-diagnostics";
    static final String KEY = "target-open";
    static final String FLAG = "IDROID_DUO_FORMAT_OPEN_TRACE";

    private DuoFormatLog() {}

    static void configure(ProcessBuilder builder, boolean duo, boolean optedIn) {
        // A stale inherited value must never opt a user in.
        if (duo && optedIn) builder.environment().put(FLAG, "1");
        else builder.environment().remove(FLAG);
    }
}
