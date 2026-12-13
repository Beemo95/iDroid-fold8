# SPDX-License-Identifier: GPL-3.0-or-later
"""Read one c9dae31 raw formatter stderr log via stdin. Never echo input.

This is observational, not an attestation. Guest and kernel share the log.
A missing event is not evidence of absence. Do not feed merged APK logs.
"""
import json
import re
import sys

EXE = r"(?:/sbin|/System/Library/Filesystems/apfs\.fs)/newfs_apfs"
ENTRY = re.compile(r"Duo experimental entry: " + EXE + r" pc=\S+ sp=\S+ thread=\d+")
HANDOFF = re.compile(r"exec " + EXE + r": dyld \S+ sp \S+")
OPEN = re.compile(r"disk0s1: open (requested|registered|unregistered) raw=(-?\d+) errno=(\d+)")
IO = re.compile(r"disk0s1: (begin|end) (ioctl|(?:p?writev?(?:_nocancel)?|guarded_(?:writev?|pwrite)_np)) "
                r"request=(0|0x[0-9a-f]+)(?: errno=(\d+) result=(\d+))?")


def classify(lines):
    events = []
    active = started = False
    for i, raw in enumerate(lines, 1):
        line = raw.rstrip("\r\n")
        if ENTRY.fullmatch(line):
            if started or events:
                raise ValueError("mixed sessions; supply one raw formatter log")
            started = True
            label = "dyld_prepared"
        elif HANDOFF.fullmatch(line):
            if active or any(e["event"] == "dyld_handoff_pending" for e in events):
                raise ValueError("mixed sessions; supply one raw formatter log")
            label = "dyld_handoff_pending"
        elif line == "disk0s1: formatter trace v1 active":
            if active:
                raise ValueError("mixed sessions; supply one raw formatter log")
            active = True
            label = "formatter_syscall"
        elif not active:
            continue
        elif line == "FIODTYPE fd=2 result=ENOTTY log_file=1":
            label = "stderr_log_query"
        elif m := OPEN.fullmatch(line):
            label = "open_" + m[1]
            if m[1] == "registered" and int(m[3]):
                label = "open_error"
        elif m := IO.fullmatch(line):
            if (m[1] == "end") != (m[4] is not None):
                continue
            label = "disk_ioctl" if m[2] == "ioctl" else "disk_write"
            if m[1] == "begin":
                label += "_attempt"
            elif int(m[4]):
                label += "_error"
            elif m[2] == "ioctl":
                label += "_returned_ok"
            else:
                label += "_positive_return" if int(m[5]) else "_zero_return"
        else:
            continue
        if len(events) >= 64:
            raise ValueError("too many markers; check input")
        events.append({"line": i, "event": label})
    # Neither proc.cpp marker proves entry: both precede idroid_enter_guest_regs.
    # bsd.cpp traces can also be emitted by constructors, not just main.
    return {"events": events, "application_main": "UNKNOWN", "format_success": "UNKNOWN"}


if __name__ == "__main__":
    try:
        print(json.dumps(classify(sys.stdin), indent=2))
    except ValueError as exc:
        sys.exit(str(exc))
