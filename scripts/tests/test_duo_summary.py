# SPDX-License-Identifier: GPL-3.0-or-later
import contextlib
import io
import sys
import unittest
from guest_startup import verify


class Summary(unittest.TestCase):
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
