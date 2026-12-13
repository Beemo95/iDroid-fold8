# SPDX-License-Identifier: GPL-3.0-or-later
"""Run from repo root. A successful marker alone is insufficient."""
import os
import signal
import subprocess
import sys


def verify(command, timeout=120, *, main_only=False):
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          start_new_session=True) as proc:
        try:
            output, _ = proc.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            proc.wait()
            return False
    markers = [line for line in output.splitlines() if line.startswith(b"startup:") or line == b"done"]
    expected = [b"startup:bare_main"] if main_only else [b"startup:constructor", b"startup:main", b"done"]
    return proc.returncode == 0 and markers == expected


if __name__ == "__main__":
    sys.exit(0 if verify(["scripts/run.sh", "/usr/local/bin/startup"]) else 1)
