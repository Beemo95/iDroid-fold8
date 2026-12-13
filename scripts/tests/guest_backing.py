# SPDX-License-Identifier: GPL-3.0-or-later
"""Hosted ephemeral iPhone14 fixture only. Never use run.sh: it recreates missing disks."""
import os
from pathlib import Path
import signal
import stat

from guest_startup import verify


DISK_SIZE = 128 << 30


def regular(path):
    if path.resolve(strict=True) != path or not stat.S_ISREG(path.lstat().st_mode):
        raise ValueError("expected private regular file")
    return path.lstat()


def compare(work, guest, kernel):
    root = work / "root"
    image = work / "disks/disk0s1"
    reg = root / "System/Library/Caches/idroid/registry.bin"
    info = regular(image)
    if info.st_uid != os.getuid() or info.st_nlink != 1 or info.st_size != DISK_SIZE:
        raise ValueError("unexpected image")
    with image.open("rb") as f:
        f.seek(32)
        if f.read(4) != b"NXSB":
            raise ValueError("expected freshly formatted disk")
    regular(reg)
    before = reg.read_bytes()
    if not before:
        raise ValueError("missing registry")
    private = work / "backing-test"
    private.mkdir(mode=0o700)
    held = private / "held"
    payload = root / "idroid-smoke"
    payload.mkdir(mode=0o700)
    fixture = payload / "mainonly"
    content = guest.read_bytes()
    with fixture.open("xb") as f:
        f.write(content)
    fixture.chmod(0o700)

    def run(name):
        scratch = private / name
        scratch.mkdir(mode=0o700)
        ok = verify([kernel, "--root", root, "--scratch", scratch, "--panel-port", "0",
                     "--log", "load", "/idroid-smoke/mainonly"], main_only=True)
        regular(reg)
        regular(fixture)
        if reg.read_bytes() != before or fixture.read_bytes() != content:
            raise RuntimeError("shared input changed")
        print("Backing", name, "PASS" if ok else "FAIL", flush=True)
        if not ok:
            raise RuntimeError("control did not pass")

    run("present")
    now = regular(image)
    if (not os.path.samestat(now, info) or now.st_size != info.st_size or
            now.st_mtime_ns != info.st_mtime_ns or os.path.lexists(held)):
        raise RuntimeError("baseline disk changed")
    try:
        image.rename(held)
        run("absent")
    finally:
        if os.path.lexists(held):
            if os.path.lexists(image) or not os.path.samestat(regular(held), info):
                raise RuntimeError("refusing to overwrite unexpected replacement")
            held.rename(image)
    if not os.path.samestat(regular(image), info):
        raise RuntimeError("disk not restored")
    print("Backing restored", flush=True)


def terminate(*_):
    raise SystemExit(1)


if __name__ == "__main__":
    env = os.environ
    work = Path.cwd() / "work/local"
    if (env.get("GITHUB_REF") != "refs/heads/ci/guest-backing" or
            env.get("BACKING_RUNNER") != "github-hosted" or
            env.get("IDROID_TARGET") != "local" or
            env.get("GITHUB_WORKSPACE") != str(Path.cwd()) or
            env.get("IDROID_LOCAL_DIR") != str(work) or work.resolve(strict=True) != work):
        raise SystemExit("requires disposable hosted fixture")
    signal.signal(signal.SIGTERM, terminate)
    compare(work, Path("build/guest/mainonly"), Path("build/android/ikernel"))
