# SPDX-License-Identifier: GPL-3.0-or-later
"""Empty-root host admission test. No firmware or guest executable is supplied."""
from pathlib import Path
import platform
import re
import subprocess
import sys
import tempfile


def verdict(code, output):
    lines = output.splitlines()
    if b"Duo GPU mode: CPU" not in lines:
        return "unknown"
    accepted = b"Duo experimental compatibility gate passed; guest execution remains unverified" in lines
    rejected = any(re.fullmatch(rb"Duo experimental boot: PAC lifecycle=(?:pass|not proven); instruction compatibility=(?:pass|not proven)", line)
                   for line in lines if b"not proven" in line)
    if rejected and not accepted and code == 134 and b"ikernel: fatal:" in lines:
        return "host-rejected"
    if accepted and not rejected and code == 134 and b"ikernel: fatal:" in lines:
        if any(line.startswith(b"Duo exec cache:") for line in lines):
            return "host-accepted-empty-cache"
        return "host-accepted-later-init-stopped"
    return "unknown"


def check():
    if (platform.system(), platform.machine()) != ("Linux", "aarch64"):
        return "unsupported-host"
    kernel = Path("build/android/ikernel").resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="duo-empty-") as directory:
        work = Path(directory)
        root, scratch = work / "root", work / "scratch"
        meta = root / "System/Library/Caches/idroid"
        meta.mkdir(parents=True)
        # Synthetic model selector only; all production checks remain enabled.
        (meta / "identity").write_text("machine=iPhone19,4\nboard=V68AP\ntarget_type=V68\n"
                                       "os_version=27.2.1\nos_build=24B91034\n")
        scratch.mkdir()
        result = subprocess.run([kernel, "--duo-experimental", "--root", root, "--scratch",
                                 scratch, "--panel-port", "0", "/idroid-smoke/not-present"],
                                cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=45)
        return verdict(result.returncode, result.stdout)


if __name__ == "__main__":
    try:
        phase = check()
    except (OSError, subprocess.TimeoutExpired):
        phase = "launcher-failure-or-timeout"
    print("Duo empty root:", phase)
    sys.exit(0 if phase == "host-accepted-empty-cache" else 1)
