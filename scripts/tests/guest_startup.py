# SPDX-License-Identifier: GPL-3.0-or-later
"""Run from repo root. A successful marker alone is insufficient."""
import os
import signal
import subprocess
import sys
import time


def _report(output, code, main_only=False):
    # Only public fixed categories leave this function, never guest-supplied text.
    lines = output.splitlines()
    # Only count exact, bounded test-build observations. Handler returns are
    # not proof of successful registration, a blocked wait, or application entry.
    for kind in ("file", "registration", "mutex", "condition", "event", "message", "semaphore", "timer"):
        prefix = b"startup-call " + kind.encode() + b" "
        entered = lines.count(prefix + b"entered")
        completed = lines.count(prefix + b"completed")
        capped = lines.count(prefix + b"capped")
        if not (entered or completed or capped):
            continue
        if entered > 16 or completed > entered or capped > 1 or (capped and entered != 16):
            print(f"Duo calls: {kind} inconsistent", flush=True)
            continue
        suffix = " capped" if capped else ""
        print(f"Duo calls: {kind} entered={entered} completed={completed}{suffix}", flush=True)
    checks = (
        (b"Duo GPU mode: CPU", "identity_selected"),
        (b"Duo experimental compatibility gate passed;", "host_preflight_pass"),
        (b"Duo experimental boot: PAC lifecycle=", "host_preflight_rejected"),
        (b"Duo exec cache:", "cache_prepare_failed"),
        (b"ikernel: cannot load /idroid-smoke/startup:", "fixture_load_failed"),
        (b"Duo exec: cannot construct initial stack", "stack_prepare_failed"),
        (b"Duo exec: cannot map standalone dyld", "loader_map_failed"),
        (b"Duo experimental entry: /idroid-smoke/startup ", "loader_prepared"),
        (b"exec /idroid-smoke/startup: dyld ", "startup_wait_cleared"),
    )
    for prefix, label in checks:
        if main_only:
            prefix = prefix.replace(b"/idroid-smoke/startup", b"/idroid-smoke/mainonly")
        if any(line.startswith(prefix) for line in lines):
            print("Duo phase: " + label, flush=True)
    for line, label in [(b"startup:bare_main", "bare_main"), (b"startup:constructor", "constructor"), (b"startup:main", "main"), (b"done", "done")]:
        if line in lines:
            print("Duo witness: " + label, flush=True)
    print("Duo process: " + ("timeout" if code is None else "status=" + str(code)), flush=True)


def _activity(pid):
    # Linux task stat: field 3 state, 14+15 user/system CPU ticks. Never
    # include comm, paths, IDs, or any other data in the report.
    try:
        with open(f"/proc/{pid}/task/{pid}/stat", "rb") as stat:
            fields = stat.read().rsplit(b") ", 1)[1].split()
        return fields[0], int(fields[11]) + int(fields[12])
    except (OSError, IndexError, ValueError):
        return None


def _category(samples):
    if len(samples) < 2 or None in samples:
        return "unknown"
    states = {state for state, ticks in samples}
    if samples[-1][1] > samples[0][1]:
        return "leader_cpu_ticks_advanced"
    if samples[-1][1] == samples[0][1]:
        if states <= {b"S", b"D"}:
            return "leader_wait_samples_no_ticks"
        if states == {b"R"}:
            return "leader_runnable_samples_no_ticks"
    return "unknown"


def _communicate(proc, timeout, samples):
    if samples is not None:
        # Keep draining the pipe. Only observe the final quarter of the existing
        # deadline; samples do not imply guest instruction or application progress.
        deadline = time.monotonic() + timeout
        for remaining in (timeout / 4, timeout / 8):
            try:
                return proc.communicate(timeout=max(0, deadline - time.monotonic() - remaining))
            except subprocess.TimeoutExpired:
                samples.append(_activity(proc.pid))
        timeout = max(0, deadline - time.monotonic())
    return proc.communicate(timeout=timeout)


def verify(command, timeout=120, *, cwd=None, report=False, main_only=False):
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          start_new_session=True, cwd=cwd) as proc:
        try:
            samples = [] if report and sys.platform == "linux" else None
            output, _ = _communicate(proc, timeout, samples)
        except subprocess.TimeoutExpired as exc:
            # communicate() also waits for pipe EOF. A descendant can keep
            # that pipe open after the leader exits. Sample before cleanup:
            # proc.wait() after SIGKILL cannot recover this distinction.
            status = proc.poll()
            if samples is not None and status is None:
                samples.append(_activity(proc.pid))
                print("Duo activity: " + _category(samples), flush=True)
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            proc.wait()
            if report:
                _report(exc.output or b"", None, main_only)
                print("Duo process: " + ("leader_not_exited_at_poll" if status is None else
                      "leader_exited_at_poll=" + str(status)), flush=True)
            return False
    if report:
        _report(output, proc.returncode, main_only)
    markers = [line for line in output.splitlines() if line.startswith(b"startup:") or line == b"done"]
    expected = [b"startup:bare_main"] if main_only else [b"startup:constructor", b"startup:main", b"done"]
    ordered = markers == expected
    if report and not ordered:
        print("Duo witness: missing_or_out_of_order", flush=True)
    return proc.returncode == 0 and ordered


if __name__ == "__main__":
    sys.exit(0 if verify(["scripts/run.sh", "/usr/local/bin/startup"]) else 1)
