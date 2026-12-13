# SPDX-License-Identifier: GPL-3.0-or-later
"""Fixture-level tests only: no downloads, iDroid runtime or IPSW."""
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import paired_startup as pair


class Paired(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.work = Path(temp.name).resolve()
        self.bundle = self.work / "bundle"
        self.bundle.mkdir()
        self.expected = {}
        for name in pair.INPUTS:
            # Synthetic type labels for the Python reader only; never executed.
            prefix = (struct.pack("<4I", 0xfeedfacf, 0x100000c, 2, 2) if name in pair.MARKS
                      else b"\x7fELF\x02\x01" + bytes(12) + b"\xb7\x00")
            body = prefix + name.encode()
            (self.bundle / name).write_bytes(body)
            self.expected[name] = hashlib.sha256(body).hexdigest()

    def test_pinned_inputs(self):
        pair.inputs(self.bundle, self.expected)
        for name in pair.INPUTS:
            with self.subTest(name=name), self.assertRaises(ValueError):
                pair.inputs(self.bundle, {**self.expected, name: ""})
        (self.bundle / "mainonly").write_bytes((self.bundle / "startup").read_bytes())
        with self.assertRaises(ValueError):
            pair.inputs(self.bundle, self.expected)

    def test_alias_and_wrong_platform(self):
        path = self.bundle / "startup"
        other = self.work / "other"
        path.rename(other)
        path.symlink_to(other)
        with self.assertRaises(ValueError):
            pair.inputs(self.bundle, self.expected)
        path.unlink()
        path.write_bytes(b"host-not-guest" * 2)
        self.expected["startup"] = hashlib.sha256(path.read_bytes()).hexdigest()
        with self.assertRaises(ValueError):
            pair.inputs(self.bundle, self.expected)

    def test_guarded_entry(self):
        with patch.dict(os.environ, {}, clear=True), patch.object(pair, "fetch") as fetch:
            with self.assertRaises(ValueError):
                pair.main("duo")
            fetch.assert_not_called()

    def test_download_contract(self):
        archive = self.work / "synthetic"
        archive.write_bytes(b"tiny")
        with patch.dict(pair.RESTORES, {"duo": ("example", 4, hashlib.sha256(b"tiny").hexdigest())}), \
                patch.object(subprocess, "run") as curl:
            curl.return_value.stdout = b"200"
            pair.fetch("duo", archive)
            self.assertEqual(curl.call_args.args[0][-1], pair.CDN + "example")
            for code, body in [(b"206", b"tiny"), (b"200", b"tin"), (b"200", b"test")]:
                archive.write_bytes(body)
                curl.return_value.stdout = code
                with self.assertRaises(ValueError):
                    pair.fetch("duo", archive)

    def test_prepare_contract(self):
        def fake_prepare(cmd, **kwargs):
            cwd = kwargs["cwd"]
            self.assertTrue(kwargs["check"])
            if cmd[1] == "duo-prepare-root":
                self.assertEqual(cmd[2:], ["-ipsw", cwd / "restore.ipsw", "-out", cwd / "stage"])
                self.assertEqual(kwargs["stdin"], subprocess.DEVNULL)
                (cwd / "stage").mkdir()
                (cwd / "stage/duo-status.txt").write_bytes(pair.PREPARED)
            else:
                self.assertEqual(cmd[1:], ["install", "-local-ipsw", "-firmware", cwd / "stage/firmware",
                                          "-root", cwd / "stage/root", "-ikernel", self.bundle / "ikernel"])
                self.assertEqual(kwargs["stdin"].read(), b"tiny")
            (cwd / "stage/root").mkdir()
        with patch.object(pair, "fetch", side_effect=lambda target, archive: archive.write_bytes(b"tiny")), \
                patch.object(subprocess, "run", side_effect=fake_prepare):
            for target in pair.RESTORES:
                work = self.work / target
                work.mkdir()
                self.assertEqual(pair.prepare(target, work, self.bundle), work / "stage")

    def test_same_input_and_arguments(self):
        calls, reports = [], []
        def record(cmd, stage, name):
            self.assertEqual(cmd[0], self.bundle / "ikernel")
            self.assertEqual("--duo-experimental" in cmd, stage.parent.name == "duo")
            self.assertEqual(cmd[-9:], ["--root", stage / "root", "--scratch", stage.parent / ("scratch-" + name),
                                        "--panel-port", "0", "--log", "load", "/idroid-smoke/" + name])
            calls.append((name, (stage / "root/idroid-smoke" / name).read_bytes()))
            return ("timeout", False) if name == "mainonly" else ("0", True)
        with patch.object(pair, "run_case", side_effect=record):
            for target in pair.RESTORES:
                work = self.work / target
                (work / "stage/root").mkdir(parents=True)
                self.assertFalse(pair.witness(target, work, work / "stage", self.bundle,
                                              self.expected, reports.append))
        self.assertEqual(len(calls), 4)
        self.assertEqual(calls[:2], calls[2:])
        self.assertEqual(sum("PASS" in line for line in reports), 2)

    def test_last_run_change(self):
        def change(cmd, stage, name):
            if name == "startup":
                for path in [stage / "root/idroid-smoke/startup", self.bundle / "startup"]:
                    path.write_bytes(b"another build")
            return "0", True
        (self.work / "stage/root").mkdir(parents=True)
        with patch.object(pair, "run_case", side_effect=change), self.assertRaises(ValueError):
            pair.witness("duo", self.work, self.work / "stage", self.bundle, self.expected, lambda _: None)

    def test_timeout_separates_body_from_pipe_lifetime(self):
        cases = [
            ("import time;time.sleep(4)", "not_exited", "open", "0/1"),
            ("import time;print('startup:bare_main',flush=True);time.sleep(4)", "not_exited", "open", "1/1"),
            ("import time,os;print('startup:bare_main',flush=True);os.close(1);time.sleep(4)",
             "not_exited", "eof", "1/1"),
            ("import time;print('startup:constructor',flush=True);time.sleep(4)", "not_exited", "open", "1/3"),
            ("import time;print('startup:other',flush=True);time.sleep(4)", "not_exited", "open", "unexpected"),
            ("import subprocess;print('startup:bare_main',flush=True);"
             "subprocess.Popen(['sleep','4']);raise SystemExit(0)", "exited:0", "open", "1/1"),
            ("import subprocess;subprocess.Popen(['sleep','4']);raise SystemExit(7)", "exited:7", "open", "0/1"),
        ]
        for code, leader, pipe, seen in cases:
            with self.subTest(leader=leader, pipe=pipe, seen=seen):
                cmd = [sys.executable, "-c", "print('DO_NOT_RELAY',flush=True);" + code]
                name = "startup" if seen == "1/3" else "mainonly"
                result = pair.run_case(cmd, self.work, name, timeout=0.6)
                self.assertEqual(result, (f"timeout leader={leader} stdout={pipe} cleanup=eof observed={seen}", False))
                self.assertNotIn("DO_NOT_RELAY", str(result))

    def test_private_status_only(self):
        self.assertEqual(pair.progress(b"startup:constructor\nstartup:main\n", "startup"), "2/3")
        self.assertEqual(pair.progress(b"startup:bare_main", "mainonly"), "incomplete")
        self.assertEqual(pair.progress(b"x" * 65537, "mainonly"), "overflow")
        read, write = os.pipe()
        with os.fdopen(read, "rb") as stream, os.fdopen(write, "wb", buffering=0) as writer:
            self.assertEqual(pair.pipe_state(stream), "open")
            writer.write(b"X")
            self.assertEqual(pair.pipe_state(stream), "pending")
            writer.close()
            self.assertEqual(pair.pipe_state(stream), "eof")

    def test_process_outcomes(self):
        for text, code, exact in [("startup:bare_main", 0, True), ("startup:bare_main", 7, True),
                                  ("done", 0, False), ("startup:bare_main\nstartup:bare_main", 0, False)]:
            args = [sys.executable, "-c", "import sys; print(sys.argv[1]);sys.exit(int(sys.argv[2]))", text, str(code)]
            status = str(code) if exact else f"{code} observed=unexpected"
            self.assertEqual(pair.run_case(args, self.work, "mainonly"), (status, exact))
        timeout = [sys.executable, "-c", "import time; time.sleep(2)"]
        self.assertEqual(pair.run_case(timeout, self.work, "startup", timeout=0.05),
                         ("timeout leader=not_exited stdout=open cleanup=eof observed=0/3", False))


if __name__ == "__main__":
    unittest.main()
