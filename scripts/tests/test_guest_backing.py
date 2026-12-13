# SPDX-License-Identifier: GPL-3.0-or-later
import tempfile
from pathlib import Path
import unittest
from unittest.mock import patch

import guest_backing as b


class Backing(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.work = Path(tmp.name).resolve()
        self.image = self.work / "disks/disk0s1"
        self.reg = self.work / "root/System/Library/Caches/idroid/registry.bin"
        self.image.parent.mkdir()
        self.reg.parent.mkdir(parents=True)
        self.reg.write_bytes(b"registry")
        self.image.write_bytes(bytes(32) + b"NXSB")
        self.ino = self.image.stat().st_ino
        self.guest = self.work / "guest"
        self.guest.write_bytes(b"fixture")
        self.kernel = self.work / "fake"
        self.kernel.write_text("#!/bin/sh\necho startup:bare_main\n")
        self.kernel.chmod(0o700)
        size = patch.object(b, "DISK_SIZE", 36)
        size.start()
        self.addCleanup(size.stop)

    def compare(self):
        try:
            b.compare(self.work, self.guest, self.kernel)
        finally:
            self.assertEqual(self.image.stat().st_ino, self.ino)
            self.assertEqual(self.image.read_bytes(), bytes(32) + b"NXSB")

    def test_host_process(self):
        self.compare()

    def test_order(self):
        seen = []
        def check(cmd, main_only):
            self.assertTrue(main_only)
            self.assertEqual(cmd[-1], "/idroid-smoke/mainonly")
            self.assertEqual(self.reg.read_bytes(), b"registry")
            seen.append((cmd[4].name, self.image.exists()))
            return True
        with patch.object(b, "verify", check):
            self.compare()
        self.assertEqual(seen, [("present", True), ("absent", False)])

    def test_failed_first(self):
        with patch.object(b, "verify", return_value=False) as launch, self.assertRaises(RuntimeError):
            self.compare()
        self.assertEqual(launch.call_count, 1)

    def test_failed_second(self):
        with patch.object(b, "verify", side_effect=[True, False]), self.assertRaises(RuntimeError):
            self.compare()

    def test_error_second(self):
        with patch.object(b, "verify", side_effect=[True, OSError()]), self.assertRaises(OSError):
            self.compare()

    def test_cancel_second(self):
        with patch.object(b, "verify", side_effect=[True, SystemExit()]), self.assertRaises(SystemExit):
            self.compare()

    def test_alias_blocked(self):
        self.image.rename(self.work / "other")
        self.image.symlink_to(self.work / "other")
        with patch.object(b, "verify") as launch, self.assertRaises(ValueError):
            self.compare()
        launch.assert_not_called()


if __name__ == "__main__":
    unittest.main()
