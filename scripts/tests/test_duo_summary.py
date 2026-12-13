# SPDX-License-Identifier: GPL-3.0-or-later
import contextlib
import io
import sys
import unittest
from unittest.mock import mock_open, patch
from guest_startup import _activity, _category, verify


class Summary(unittest.TestCase):
    def test_timeout_leader_status(self):
        for source, outcome in [
            ("import time; time.sleep(10)", "leader_not_exited_at_poll"),
            ("import subprocess; subprocess.Popen(['sleep', '10']); raise SystemExit(17)",
             "leader_exited_at_poll=17"),
            ("import subprocess; subprocess.Popen(['sleep', '10'])", "leader_exited_at_poll=0"),
        ]:
            with self.subTest(outcome=outcome), contextlib.redirect_stdout(io.StringIO()) as capture:
                # Even an ordered complete marker set must fail on timeout.
                source = "print('startup:constructor\\nstartup:main\\ndone', flush=True); " + source
                self.assertFalse(verify([sys.executable, "-c", source], timeout=1, report=True))
                self.assertIn("Duo witness: main", capture.getvalue())
                self.assertIn("Duo process: timeout", capture.getvalue())
                self.assertIn("Duo process: " + outcome, capture.getvalue())

    def test_task_stat(self):
        raw = b"123 (noisy ) task) S " + b"0 " * 10 + b"72 8 999"
        with patch("builtins.open", mock_open(read_data=raw)):
            self.assertEqual(_activity(123), (b"S", 80))
        with patch("builtins.open", side_effect=PermissionError):
            self.assertIsNone(_activity(123))
        self.assertEqual(_category([(b"R", 1), (b"S", 2)]), "leader_cpu_ticks_advanced")
        self.assertEqual(_category([(b"D", 1), (b"S", 1)]), "leader_wait_samples_no_ticks")
        self.assertEqual(_category([(b"R", 1)] * 3), "leader_runnable_samples_no_ticks")
        self.assertEqual(_category([(b"R", 1), None]), "unknown")

    def test_late_output_and_timeout(self):
        for delay, expected in [(0.85, True), (3, False)]:
            with patch("sys.platform", "linux"), patch("guest_startup._activity", return_value=(b"S", 9)), \
                    contextlib.redirect_stdout(io.StringIO()) as capture:
                source = ("import time; print('startup:constructor', flush=True); "
                          f"time.sleep({delay}); print('startup:main\\ndone', flush=True)")
                self.assertEqual(verify([sys.executable, "-c", source], timeout=1, report=True), expected)
                self.assertEqual("leader_wait_samples_no_ticks" in capture.getvalue(), not expected)

    def test_mainonly_protocol(self):
        for output, code, expected in [
            ("startup:bare_main", 0, True), ("startup:bare_main", 34, False),
            ("startup:constructor", 0, False), ("startup:main", 0, False),
            ("startup:bare_main\nstartup:bare_main", 0, False),
            ("startup:constructor\nstartup:main\ndone", 0, False)
        ]:
            with self.subTest(output=output, code=code):
                cmd = [sys.executable, "-c", "import sys;print(sys.argv[1]);sys.exit(int(sys.argv[2]))",
                       output, str(code)]
                self.assertEqual(verify(cmd, main_only=True), expected)

    def test_bounded_categories_are_not_guest_markers(self):
        cmd = [sys.executable, "-c", """
print("startup-call registration entered")
print("startup-call registration completed")
print("startup-call semaphore entered")
print("startup-call message entered\\nstartup-call message completed\\n" * 16, end="")
print("startup-call message capped")
print("startup-call file entered\\n" * 17, end="")
print("startup-call event completed")
print("startup-call unknown private")
"""]
        with contextlib.redirect_stdout(io.StringIO()) as capture:
            self.assertFalse(verify(cmd, report=True))
        output = capture.getvalue()
        self.assertIn("Duo calls: registration entered=1 completed=1", output)
        self.assertIn("Duo calls: semaphore entered=1 completed=0", output)
        self.assertIn("Duo calls: message entered=16 completed=16 capped", output)
        self.assertIn("Duo calls: file inconsistent", output)
        self.assertIn("Duo calls: event inconsistent", output)
        self.assertNotIn("private", output)
        self.assertNotIn("Duo witness: main", output)

    def test_summary(self):
        for output, code, phase, success in [
            ("Duo experimental boot: PAC lifecycle=private", 134, "host_preflight_rejected", False),
            ("Duo exec cache: private", 134, "cache_prepare_failed", False),
            ("ikernel: cannot load /idroid-smoke/startup: private", 127, "fixture_load_failed", False),
            ("exec /idroid-smoke/startup: dyld private", 0, "startup_wait_cleared", False),
            ("Duo experimental entry: /idroid-smoke/startup private", 0, "loader_prepared", False),
            ("startup:constructor\nstartup:main\ndone", 7, "status=7", False),
            ("startup:constructor\nstartup:main\ndone", 0, "status=0", True),
        ]:
            with self.subTest(phase=phase), contextlib.redirect_stdout(io.StringIO()) as capture:
                cmd = [sys.executable, "-c", "import sys;print(sys.argv[1]);sys.exit(int(sys.argv[2]))",
                       output, str(code)]
                self.assertEqual(verify(cmd, report=True), success)
                self.assertIn(phase, capture.getvalue())
                self.assertNotIn("private", capture.getvalue())


if __name__ == "__main__":
    unittest.main()
