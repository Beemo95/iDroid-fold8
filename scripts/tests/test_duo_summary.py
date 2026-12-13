# SPDX-License-Identifier: GPL-3.0-or-later
import contextlib
import io
import sys
import unittest
from guest_startup import verify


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

    def test_summary(self):
        for output, code, phase, success in [
            ("Duo experimental boot: PAC lifecycle=private", 134, "host_preflight_rejected", False),
            ("Duo exec cache: private", 134, "cache_prepare_failed", False),
            ("ikernel: cannot load /idroid-smoke/startup: private", 127, "fixture_load_failed", False),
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
