# SPDX-License-Identifier: GPL-3.0-or-later
"""Run from repo root. A successful marker alone is insufficient."""
import os
import signal
import subprocess
import sys


def _report(output, code):
    # Only public fixed categories leave this function, never guest-supplied text.
    lines = output.splitlines()
    checks = (
        (b"Duo GPU mode: CPU", "identity_selected"),
        (b"Duo experimental compatibility gate passed;", "host_preflight_pass"),
        (b"Duo experimental boot: PAC lifecycle=", "host_preflight_rejected"),
        (b"Duo exec cache:", "cache_prepare_failed"),
        (b"ikernel: cannot load /idroid-smoke/startup:", "fixture_load_failed"),
        (b"Duo exec: cannot construct initial stack", "stack_prepare_failed"),
        (b"Duo exec: cannot map standalone dyld", "loader_map_failed"),
        (b"Duo experimental entry: /idroid-smoke/startup ", "loader_prepared"),
    )
    for prefix, label in checks:
        if any(line.startswith(prefix) for line in lines):
            print("Duo phase: " + label, flush=True)
    for line, label in [(b"startup:constructor", "constructor"), (b"startup:main", "main"), (b"done", "done")]:
        if line in lines:
            print("Duo witness: " + label, flush=True)
    print("Duo process: " + ("timeout" if code is None else "status=" + str(code)), flush=True)


def verify(command, timeout=120, *, cwd=None, report=False):
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          start_new_session=True, cwd=cwd) as proc:
        try:
            output, _ = proc.communicate(timeout=timeout)
        except subprocess.TimeoutExpired as exc:
            # communicate() also waits for pipe EOF. A descendant can keep
            # that pipe open after the leader exits. Sample before cleanup:
            # proc.wait() after SIGKILL cannot recover this distinction.
            status = proc.poll()
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            proc.wait()
            if report:
                _report(exc.output or b"", None)
                print("Duo process: " + ("leader_not_exited_at_poll" if status is None else
                      "leader_exited_at_poll=" + str(status)), flush=True)
            return False
    if report:
        _report(output, proc.returncode)
    markers = [line for line in output.splitlines() if line.startswith(b"startup:") or line == b"done"]
    ordered = markers == [b"startup:constructor", b"startup:main", b"done"]
    if report and not ordered:
        print("Duo witness: missing_or_out_of_order", flush=True)
    return proc.returncode == 0 and ordered


if __name__ == "__main__":
    sys.exit(0 if verify(["scripts/run.sh", "/usr/local/bin/startup"]) else 1)
