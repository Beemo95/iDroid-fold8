# SPDX-License-Identifier: GPL-3.0-or-later
"""Linux arm64, from repo root: python3 scripts/tests/duo_startup.py LOCAL_IPSW

Use trusted build/{host/fwprep,android/ikernel,android/ikernel-trace,guest/mainonly}. No downloads.
Set TMPDIR to a disposable filesystem with >=40 GiB free. This checks only
the authored startup guest, NOT boot, disk formatting or a firmware tool.
"""
import hashlib
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

from guest_startup import verify

# Device.java and FirmwareDownload.java, iPhone19,4 24B91034
SIZE = 13445557143
SHA256 = "fd1fa0b2634c5cf8db44a7578890ce4bddd3852ca03bb99d4ebe6b2c36382645"
PREPARED = b"SYSTEM_CRYPTEX_REGISTRY_DATA_DIRS_PREPARED: not bootable; disk formatting/runtime pending\n"


def check_archive(archive):
    if not archive.is_file() or archive.stat().st_size != SIZE:
        raise ValueError("expected the pinned local Duo IPSW")
    digest = hashlib.sha256()
    with archive.open("rb") as source:
        for chunk in iter(lambda: source.read(4 << 20), b""):
            digest.update(chunk)
    if digest.hexdigest() != SHA256:
        raise ValueError("Duo IPSW checksum mismatch")


def smoke(archive):
    if platform.system() != "Linux" or platform.machine() != "aarch64":
        raise RuntimeError("requires an arm64 Linux host")
    build = Path("build").resolve()
    prep, guest = build / "host/fwprep", build / "guest/mainonly"
    cases = (("plain", build / "android/ikernel"), ("trace", build / "android/ikernel-trace"))
    if not all(p.is_file() for p in (prep, guest, *(k for _, k in cases))):
        raise RuntimeError("missing fwprep, ikernel or guest fixture")
    if cases[0][1].read_bytes() == cases[1][1].read_bytes():
        raise RuntimeError("need distinct plain and trace binaries")
    check_archive(archive)
    print("Duo archive verified", flush=True)
    with tempfile.TemporaryDirectory(prefix="duo-startup-") as directory:
        work = Path(directory).resolve()
        if shutil.disk_usage(work).free < 40 << 30:
            raise RuntimeError("need 40 GiB of temporary space")
        stage, scratch = work / "stage", work / "scratch"
        # No -ikernel here. duo-prepare-root only extracts and validates.
        subprocess.run([prep, "duo-prepare-root", "-ipsw", archive.resolve(), "-out", stage],
                       cwd=work, check=True, timeout=2700, stdout=subprocess.DEVNULL)
        root = stage / "root"
        status = stage / "duo-status.txt"
        if (stage.is_symlink() or root.is_symlink() or not root.is_dir() or
                status.is_symlink() or status.read_bytes() != PREPARED or
                (stage / "disks").is_symlink() or (stage / "disks").exists()):
            raise RuntimeError("not a fresh prepared root")
        print("Duo private root prepared", flush=True)
        scratch.mkdir(mode=0o700)
        # A new private directory only. Never overwrite firmware files or aliases.
        payload = root / "idroid-smoke"
        payload.mkdir(mode=0o700)
        staged = payload / "mainonly"
        shutil.copyfile(guest, staged)
        staged.chmod(0o700)
        print("Duo phase: fixture_staged", flush=True)
        results = []
        for name, kernel in cases:
            if staged.is_symlink() or staged.read_bytes() != guest.read_bytes():
                raise RuntimeError("guest fixture changed")
            private = scratch / name
            private.mkdir(mode=0o700)
            print(f"Duo case: {name} begin", flush=True)
            try:
                ok = verify([kernel, "--duo-experimental", "--root", root, "--scratch", private,
                             "--panel-port", "0", "--log", "load", "/idroid-smoke/mainonly"],
                            cwd=stage, report=True, timeout=120, main_only=True)
            except OSError:
                print("Duo phase: launcher_error", flush=True)
                ok = False
            print(f"Duo case: {name} {'pass' if ok else 'fail'}", flush=True)
            results.append(ok)
            if (stage / "disks").is_symlink() or (stage / "disks").exists():
                print("Duo phase: unexpected_disk", flush=True)
                raise RuntimeError("unexpected disk directory")
        if not all(results):
            raise RuntimeError("Duo startup not verified")
        print("Duo phase: cleanup_pending", flush=True)
    print("Duo startup: both controls passed")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    smoke(Path(sys.argv[1]))
