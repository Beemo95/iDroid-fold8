# SPDX-License-Identifier: GPL-3.0-or-later
import subprocess
import tempfile
import unittest
from pathlib import Path

from classify import classify

TRACE = "disk0s1: formatter trace v1 active"
PROBE = "FIODTYPE fd=2 result=ENOTTY log_file=1"


def labels(lines):
    result = classify(lines)
    assert result["application_main"] == result["format_success"] == "UNKNOWN"
    return [e["event"] for e in result["events"]]


class Lifecycle(unittest.TestCase):
    def test_loader_only(self):
        lines = ["Duo experimental entry: /sbin/newfs_apfs pc=1 sp=2 thread=3",
                 "exec /sbin/newfs_apfs: dyld 1 sp 2", "DYLD_VM_END_MWL"]
        self.assertEqual(labels(lines), ["dyld_prepared", "dyld_handoff_pending"])
        self.assertEqual(labels(lines + [TRACE, PROBE])[-2:], ["formatter_syscall", "stderr_log_query"])

    def test_first_disk_return(self):
        lines = [TRACE, "disk0s1: open requested raw=-1 errno=0",
                 "disk0s1: open registered raw=1 errno=0",
                 "disk0s1: begin ioctl request=0x40046418",
                 "disk0s1: end ioctl request=0x40046418 errno=0 result=0",
                 "disk0s1: begin pwrite request=0"]
        self.assertEqual(labels(lines)[1:], ["open_requested", "open_registered", "disk_ioctl_attempt",
                                             "disk_ioctl_returned_ok", "disk_write_attempt"])
        for err, count, outcome in [(5, 0, "error"), (0, 0, "zero_return"), (0, 512, "positive_return")]:
            self.assertEqual(labels(lines + [f"disk0s1: end pwrite request=0 errno={err} result={count}"])[-1],
                             "disk_write_" + outcome)

    def test_boundaries(self):
        self.assertEqual(labels([PROBE, "not " + TRACE, "main reached"]), [])
        self.assertEqual(labels([TRACE, "disk0s1: open registered raw=0 errno=2"])[-1], "open_error")
        with self.assertRaises(ValueError):
            classify([TRACE, TRACE])

    def test_constructor_and_main_indistinguishable(self):
        # Same harmless host stderr query before or inside main. stdout is a
        # private fixture witness. stderr uses the synthetic c9dae31 projection.
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "baseline"
            subprocess.run(["cc", "-x", "c", "-o", str(exe), "-"], text=True, check=True, input=r"""
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
static void query(void) {
    struct stat s;
    if (fstat(2, &s) || !S_ISREG(s.st_mode)) exit(2);
    puts("query");
    fputs("disk0s1: formatter trace v1 active\nFIODTYPE fd=2 result=ENOTTY log_file=1\n", stderr);
}
__attribute__((constructor)) static void init(void) {
    if (getenv("EARLY")) { query(); exit(0); }
}
int main(void) { puts("main"); query(); return 0; }
""")
            logs = []
            for env, witness in [({"EARLY": "1"}, "query\n"), ({}, "main\nquery\n")]:
                with tempfile.TemporaryFile(mode="w+") as log:
                    proc = subprocess.run([str(exe)], env=env, text=True, stdout=subprocess.PIPE,
                                          stderr=log, check=True)
                    self.assertEqual(proc.stdout, witness)
                    log.seek(0)
                    logs.append(log.readlines())
            self.assertEqual(logs[0], logs[1])
            self.assertEqual(labels(logs[0]), ["formatter_syscall", "stderr_log_query"])


if __name__ == "__main__":
    unittest.main()
