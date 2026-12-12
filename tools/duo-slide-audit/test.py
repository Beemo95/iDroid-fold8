# SPDX-License-Identifier: GPL-3.0-or-later
"""Run with python3 tools/duo-slide-audit/test.py. No firmware or device needed."""
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest


class Audit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.root = Path(tmp.name)
        cls.bin = cls.root / "audit"
        subprocess.run([os.getenv("CXX_HOST", "c++"), "-std=c++20", "-Wall", "-Wextra",
                        "-Werror", "-fsanitize=undefined", "-fno-sanitize-recover=all",
                        Path(__file__).with_name("main.cpp"), "-o", cls.bin], check=True)

    def audit(self, *args, reject=False):
        r = subprocess.run([self.bin, *map(str, args)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2 if reject else 0, r.stderr)
        if reject:
            self.assertNotIn("slot=", r.stdout)
        return r.stdout

    def test_range(self):
        for v in (0xffffffff, 0x1800000000, 1 << 42, 0xaa00001800000000):
            self.assertIn("direct=excluded", self.audit(hex(v)))
        for v in (0x100000000, 0x17ffffffff, 0xaa00000100000000):
            self.assertIn("direct=not_excluded", self.audit(hex(v)))
        for v in ("-1", "0x", "0x10000000000000000", "123oops"):
            self.audit(v, reject=True)

    def page(self, slot, size=16384, start=8, first=None, cut=0, reject=False):
        base = 0x200000000
        data, slide = self.root / "page", self.root / "table"
        words = bytearray(size)
        if first is None:
            first = (1 << 52) | 0x100
        struct.pack_into("<QQQ", words, 8, first, (1 << 63) | (1 << 52) | 0x200,
                         (0xaa << 34) | 0x8000)
        meta = struct.pack("<IIIIQHH", 5, size, 2, 0, base, 0xffff, start)
        data.write_bytes(words)
        slide.write_bytes(meta[:len(meta)-cut])
        out = self.audit(0xaa00000200008000, base, base+0x8000, data, slide,
                         1, slot, reject=reject)
        self.assertEqual(data.read_bytes(), words)
        self.assertEqual(slide.read_bytes(), meta[:len(meta)-cut])
        return out

    def test_selective_attribution(self):
        for size in (4096, 16384):
            for offset, name in [(8, "ordinary_in_region"), (16, "authenticated"),
                                 (24, "ordinary_external"), (32, "not_in_chain")]:
                out = self.page(offset, size)
                self.assertIn("slot=" + name, out)
                self.assertIn("page_ordinary_external=1 page_ordinary_exact_matches=1", out)
        self.assertIn("page_ordinary_external=0", self.page(8, start=0xffff))

    def test_reject_invalid_metadata(self):
        for case in (dict(cut=1), dict(start=3), dict(first=0x7ff << 52, size=4096),
                     dict(first=1 << 42), dict(first=(1 << 63) | 0x8000)):
            self.page(8, reject=True, **case)
        self.page(3, reject=True)


if __name__ == "__main__":
    unittest.main()
