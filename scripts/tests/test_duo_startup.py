# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic orchestration only: no firmware, adb or real ikernel."""
import hashlib
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import call, patch

import duo_startup as d


class Duo(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.addCleanup(os.chdir, os.getcwd())
        os.chdir(tmp.name)
        self.archive = Path("sample")
        self.archive.write_bytes(b"abc")
        for path in ["build/host/fwprep", "build/android/ikernel", "build/android/ikernel-trace", "build/guest/mainonly"]:
            p = Path(path)
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(path.encode())
        for mock in (patch.object(d.platform, "system", return_value="Linux"),
                     patch.object(d.platform, "machine", return_value="aarch64"),
                     patch.object(d.shutil, "disk_usage", **{"return_value.free": 50 << 30}),
                     patch.object(d, "SIZE", 3), patch.object(d, "SHA256", hashlib.sha256(b"abc").hexdigest())):
            mock.start()
            self.addCleanup(mock.stop)

    def prepare(self, cmd, **options):
        stage = cmd[-1]
        self.assertEqual(cmd, [Path("build/host/fwprep").resolve(), "duo-prepare-root",
                               "-ipsw", self.archive.resolve(), "-out", stage])
        self.assertTrue(options["check"])
        self.assertFalse(stage.exists())
        (stage / "root").mkdir(parents=True, exist_ok=True)
        (stage / "duo-status.txt").write_bytes(d.PREPARED)
        self.stage = stage

    def test_only_startup(self):
        with patch.object(d.subprocess, "run", self.prepare), patch.object(d, "verify", return_value=True) as run, patch("builtins.print"):
            d.smoke(self.archive)
            expected = []
            for name, kernel in (("plain", "ikernel"), ("trace", "ikernel-trace")):
                expected.append(call([(Path("build/android") / kernel).resolve(), "--duo-experimental",
                                      "--root", self.stage / "root", "--scratch", self.stage.parent / "scratch" / name,
                                      "--panel-port", "0", "--log", "load", "/idroid-smoke/mainonly"],
                                     cwd=self.stage, report=True, timeout=120, main_only=True))
            self.assertEqual(run.call_args_list, expected)
            self.assertFalse(self.stage.exists())

    def test_both_required_and_second_runs_after_failure(self):
        for results in [(True, False), (False, True), (OSError(), True)]:
            with patch.object(d.subprocess, "run", self.prepare), patch.object(d, "verify", side_effect=results) as run:
                with self.assertRaises(RuntimeError):
                    d.smoke(self.archive)
                self.assertEqual(run.call_count, 2)

    def test_real_host_children(self):
        for path, extra in (("ikernel", ""), ("ikernel-trace", "echo 'startup-call message entered'")):
            runner = Path("build/android") / path
            runner.write_text("#!/bin/sh\n" + extra + "\necho startup:bare_main\n")
            runner.chmod(0o700)
        with patch.object(d.subprocess, "run", self.prepare):
            d.smoke(self.archive)
            runner.write_text(runner.read_text() + "exit 1\n")
            with self.assertRaises(RuntimeError):
                d.smoke(self.archive)

    def test_reject_same_binary(self):
        Path("build/android/ikernel-trace").write_bytes(Path("build/android/ikernel").read_bytes())
        with patch.object(d.subprocess, "run") as prep, self.assertRaises(RuntimeError):
            d.smoke(self.archive)
        prep.assert_not_called()

    def test_reject_modified_witness(self):
        def changed(*args, **kwargs):
            (self.stage / "root/idroid-smoke/mainonly").write_bytes(b"changed")
            return True
        with patch.object(d.subprocess, "run", self.prepare), patch.object(d, "verify", side_effect=changed) as run:
            with self.assertRaises(RuntimeError):
                d.smoke(self.archive)
            self.assertEqual(run.call_count, 1)

    def test_reject_changed_archive(self):
        self.archive.write_bytes(b"xyz")
        with patch.object(d.subprocess, "run") as prep, self.assertRaises(ValueError):
            d.smoke(self.archive)
        prep.assert_not_called()

    def test_reject_existing_disk_or_alias(self):
        for name in ("disks", "root/idroid-smoke"):
            def prepare(*args, **kwargs):
                self.prepare(*args, **kwargs)
                (self.stage / name).symlink_to("absent")
            with patch.object(d.subprocess, "run", prepare), patch.object(d, "verify") as run:
                with self.assertRaises((RuntimeError, FileExistsError)):
                    d.smoke(self.archive)
                run.assert_not_called()

    def test_failed_guest_never_passes(self):
        with patch.object(d.subprocess, "run", self.prepare), patch.object(d, "verify", return_value=False):
            with self.assertRaises(RuntimeError):
                d.smoke(self.archive)


if __name__ == "__main__":
    unittest.main()
