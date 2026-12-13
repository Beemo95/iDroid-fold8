# SPDX-License-Identifier: GPL-3.0-or-later
"""Disposable hosted comparison. Two authored C witnesses; no device or Duo format/boot."""
import hashlib
import os
from pathlib import Path
import platform
import shutil
import select
import signal
import struct
import subprocess
import sys
import tempfile
import time

CDN = "https://updates.cdn-apple.com/2026FallFCS/"
# Device.java, FirmwareDownload.java and the stock Test workflow.
RESTORES = {
    "phone14": ("c88fcdd7-5c0b-4f57-81f3-42fc081327fc/iPhone14,7_27.2.1_24B156_Restore.ipsw",
                11435790353, None),
    "duo": ("a553d457-a2b6-4b9d-86f9-2f9d67631fd6/iPhone19,4_27.2.1_24B91034_Restore.ipsw",
            13445557143, "fd1fa0b2634c5cf8db44a7578890ce4bddd3852ca03bb99d4ebe6b2c36382645"),
}
PREPARED = b"SYSTEM_CRYPTEX_REGISTRY_DATA_DIRS_PREPARED: not bootable; disk formatting/runtime pending\n"
MARKS = {"mainonly": [b"startup:bare_main"], "startup": [b"startup:constructor", b"startup:main", b"done"]}
INPUTS = ("ikernel", "fwprep", *MARKS)


def check(path, expected):
    if path.is_symlink() or not path.is_file():
        raise ValueError("missing input")
    with path.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != expected:
            raise ValueError("input changed")


def inputs(bundle, expected):
    for name in INPUTS:
        path = bundle / name
        check(path, expected[name])
        with path.open("rb") as stream:
            hdr = stream.read(20)
        if name in MARKS:
            magic, cpu, sub, kind = struct.unpack("<4I", hdr[:16])
            if (magic, cpu, sub & 0xffffff, kind) != (0xfeedfacf, 0x100000c, 2, 2):
                raise ValueError("expected arm64e executable")
        elif hdr[:6] != b"\x7fELF\x02\x01" or hdr[18:20] != b"\xb7\x00":
            raise ValueError("expected Linux arm64 tool")


def fetch(target, archive):
    suffix, size, digest = RESTORES[target]
    result = subprocess.run(["curl", "-q", "--proto", "=https", "--silent", "--fail",
                             "--max-time", "1200", "--max-filesize", str(size), "--output",
                             archive, "--write-out", "%{http_code}", CDN + suffix],
                            check=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    if result.stdout != b"200" or archive.stat().st_size != size:
        raise ValueError("restore download incomplete")
    if digest:
        check(archive, digest)


def prepare(target, work, bundle):
    archive, stage = work / "restore.ipsw", work / "stage"
    fetch(target, archive)
    root = stage / "root"
    if target == "duo":
        # Use the existing non-installing application path. No disk or kernel argument.
        args = [bundle / "fwprep", "duo-prepare-root", "-ipsw", archive, "-out", stage]
    else:
        stage.mkdir()
        args = [bundle / "fwprep", "install", "-local-ipsw", "-firmware", stage / "firmware",
                "-root", root, "-ikernel", bundle / "ikernel"]
    with archive.open("rb") as src:
        subprocess.run(args, cwd=work, check=True, timeout=1800, stdin=src if target == "phone14" else subprocess.DEVNULL,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if stage.is_symlink() or root.is_symlink() or not root.is_dir():
        raise ValueError("not a fresh root")
    if target == "duo":
        marker = stage / "duo-status.txt"
        if marker.is_symlink() or marker.read_bytes() != PREPARED or os.path.lexists(stage / "disks"):
            raise ValueError("not a prepared-only Duo root")
    return stage


def progress(out, name):
    if len(out) > 65536:
        return "overflow"
    if out and not out.endswith(b"\n"):
        return "incomplete"
    marks = [line for line in out.splitlines() if line.startswith(b"startup:") or line == b"done"]
    expected = MARKS[name]
    if marks != expected[:len(marks)]:
        return "unexpected"
    return f"{len(marks)}/{len(expected)}"


def pipe_state(stream, settle=0):
    # After the deadline: distinguish an open writer from EOF or pending bytes.
    # Never use late data to pass a case, or emit the contents of the stream.
    if not select.select([stream], [], [], settle)[0]:
        return "open"
    return "pending" if os.read(stream.fileno(), 1) else "eof"


def run_case(command, stage, name, timeout=120):
    with subprocess.Popen(command, cwd=stage, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, start_new_session=True) as child:
        # Preserve the witness even when stdout closes before the launcher exits.
        # TimeoutExpired.output can be empty during communicate()'s final wait.
        deadline = time.monotonic() + timeout
        out = bytearray()
        while (left := deadline - time.monotonic()) > 0:
            if not select.select([child.stdout], [], [], left)[0]:
                break
            data = os.read(child.stdout.fileno(), 4096)
            if data:
                out.extend(data[:65537 - len(out)])
                continue
            try:
                status = child.wait(timeout=max(0, deadline - time.monotonic()))
            except subprocess.TimeoutExpired:
                break
            seen = progress(out, name)
            expected = len(MARKS[name])
            if seen == f"{expected}/{expected}":
                return str(status), True
            return f"{status} observed={seen}", False

        status = child.poll()
        leader = "not_exited" if status is None else f"exited:{status}"
        pipe = pipe_state(child.stdout)
        try:
            os.killpg(child.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        child.wait()
        cleanup = pipe_state(child.stdout, 0.25)
        return (f"timeout leader={leader} stdout={pipe} cleanup={cleanup} "
                f"observed={progress(out, name)}"), False


def witness(target, work, stage, bundle, expected, report):
    root = stage / "root"
    dest = root / "idroid-smoke"
    dest.mkdir(mode=0o700)
    passed = True
    for name in MARKS:
        path = dest / name
        with path.open("xb") as dst:
            dst.write((bundle / name).read_bytes())
        path.chmod(0o700)
        scratch = work / ("scratch-" + name)
        scratch.mkdir(mode=0o700)
        check(path, expected[name])
        check(bundle / "ikernel", expected["ikernel"])
        cmd = [bundle / "ikernel"]
        if target == "duo":
            cmd.append("--duo-experimental")
        cmd += ["--root", root, "--scratch", scratch, "--panel-port", "0",
                "--log", "load", "/idroid-smoke/" + name]
        status, match = run_case(cmd, stage, name)
        check(path, expected[name])
        inputs(bundle, expected)
        if target == "duo" and os.path.lexists(stage / "disks"):
            raise ValueError("unexpected disk")
        ok = status == "0" and match
        report(f"{target} {name}: exit={status} markers={'exact' if match else 'unverified'} {'PASS' if ok else 'FAIL'}")
        passed &= ok
    return passed


def main(target):
    if (target != "duo" or (platform.system(), platform.machine()) != ("Linux", "aarch64")
            or os.getenv("HOST_KIND") != "github-hosted" or os.getenv("GITHUB_EVENT_NAME") != "push"
            or os.getenv("GITHUB_REPOSITORY") != "Beemo95/iDroid-fold8"
            or os.getenv("GITHUB_REF") != "refs/heads/test/duo-stdout-state"):
        raise ValueError("not a disposable hosted pair")
    expected = {name: os.environ[name.upper() + "_SHA"] for name in INPUTS}
    bundle = Path("build/pair").resolve()
    inputs(bundle, expected)
    for name in INPUTS:
        (bundle / name).chmod(0o500)
    with open(os.environ["GITHUB_STEP_SUMMARY"], "a") as summary:
        def report(message):
            print(message, flush=True)
            print("- " + message, file=summary, flush=True)

        for name in INPUTS:
            report(f"{target} {name} SHA256: {expected[name]}")
        with tempfile.TemporaryDirectory(dir=os.environ["RUNNER_TEMP"], prefix="pair-") as tmp:
            work = Path(tmp).resolve()
            if shutil.disk_usage(work).free < (54 << 30):
                raise RuntimeError("insufficient space")
            stage = prepare(target, work, bundle)
            inputs(bundle, expected)
            report(f"{target} preparation complete")
            return witness(target, work, stage, bundle, expected, report)


if __name__ == "__main__":
    try:
        sys.exit(0 if len(sys.argv) == 2 and main(sys.argv[1]) else 1)
    except (OSError, KeyError, ValueError, RuntimeError, subprocess.SubprocessError, struct.error) as error:
        # No raw tool output, paths, or firmware content in public logs.
        sys.exit("Pair preflight or preparation failed: " + type(error).__name__)
