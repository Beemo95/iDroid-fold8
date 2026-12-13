# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the actual test-guest.sh dispatch without invoking adb or ikernel."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


class Startup(unittest.TestCase):
    def test_dispatch(self):
        source = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as root:
            scripts = Path(root) / "scripts"
            (scripts / "tests").mkdir(parents=True)
            shutil.copy(source / "test-guest.sh", scripts)
            shutil.copy(source / "tests/guest_startup.py", scripts / "tests")
            run = scripts / "run.sh"
            for lines, status, expected in [
                ("constructor main done", 0, 0), ("constructor", 0, 1),
                ("constructor done", 0, 1), ("main done", 0, 1),
                ("main constructor done", 0, 1), ("constructor main main done", 0, 1),
                ("constructor main done", 17, 1), ("done", 0, 1),
            ]:
                with self.subTest(lines=lines, status=status):
                    run.write_text('#!/bin/sh\n[ "$1" = /usr/local/bin/startup ] || exit 2\n' +
                                   ''.join('echo ' + (x if x == 'done' else 'startup:' + x) + '\n'
                                           for x in lines.split()) + f'exit {status}\n')
                    run.chmod(0o700)
                    actual = subprocess.run(["sh", "scripts/test-guest.sh", "startup"], cwd=root,
                                            capture_output=True, timeout=10)
                    self.assertEqual(actual.returncode, expected, actual.stderr)

    def test_timeout(self):
        from guest_startup import verify
        self.assertFalse(verify(["sleep", "2"], timeout=0.05))


if __name__ == "__main__":
    unittest.main()
