// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"encoding/binary"
	"errors"
	"os"
	"path/filepath"
	"testing"
)

func testDiskHeader(path string) error {
	f, err := os.OpenFile(path, os.O_WRONLY, 0)
	if err != nil {
		return err
	}
	defer f.Close()
	var h [48]byte
	copy(h[32:], "NXSB")
	binary.LittleEndian.PutUint32(h[36:], 4096)
	binary.LittleEndian.PutUint64(h[40:], uint64(duoDiskSize)/4096)
	_, err = f.WriteAt(h[:], 0)
	return err
}

func TestDuoDiskFormat(t *testing.T) {
	dir := t.TempDir()
	image := filepath.Join(dir, "disks", "disk0s1")
	calls := 0
	format := func() error { calls++; return testDiskHeader(image) }
	if err := duoFormatDisk(dir, format); err != nil {
		t.Fatal(err)
	}
	if err := duoFormatDisk(dir, format); err != nil || calls != 1 {
		t.Fatalf("reformat: %v %d", err, calls)
	}
	if err := os.Truncate(image, 48); err != nil {
		t.Fatal(err)
	}
	if err := duoFormatDisk(dir, format); err == nil || calls != 1 {
		t.Fatal("invalid existing image accepted")
	}
}

func TestDuoDiskFailedFormatter(t *testing.T) {
	dir := t.TempDir()
	image := filepath.Join(dir, "disks", "disk0s1")
	if err := duoFormatDisk(dir, func() error {
		if err := testDiskHeader(image); err != nil {
			return err
		}
		return errors.New("failed after header")
	}); err == nil {
		t.Fatal("formatter failure accepted")
	}
	if _, err := os.Stat(image); err != nil {
		t.Fatal("partial disk not preserved", err)
	}
	if _, err := os.Stat(filepath.Join(dir, "disks", "duo-format-ready")); !os.IsNotExist(err) {
		t.Fatal("unexpected ready marker", err)
	}
	if err := duoFormatDisk(dir, func() error { t.Fatal("reformatted partial disk"); return nil }); err == nil {
		t.Fatal("partial disk accepted")
	}
}

func TestDuoDiskRejectsSymlink(t *testing.T) {
	dir, outside := t.TempDir(), t.TempDir()
	if err := os.Symlink(outside, filepath.Join(dir, "disks")); err != nil {
		t.Fatal(err)
	}
	if err := duoFormatDisk(dir, func() error { t.Fatal("ran formatter"); return nil }); err == nil {
		t.Fatal("symlink accepted")
	}
	if entries, err := os.ReadDir(outside); err != nil || len(entries) != 0 {
		t.Fatal("external writes", err)
	}
}

func TestDuoArchiveFailedDisk(t *testing.T) {
	dir := t.TempDir()
	disks := filepath.Join(dir,"disks")
	image := filepath.Join(disks,"disk0s1")
	if err := duoArchiveFailedDisk(dir); err != nil { t.Fatal(err) }
	if err := duoFormatDisk(dir, func() error { return errors.New("failed") }); err == nil { t.Fatal("accepted failure") }
	if err := duoArchiveFailedDisk(dir); err != nil { t.Fatal(err) }
	if _, err := os.Lstat(disks); !os.IsNotExist(err) { t.Fatal("old disk still active", err) }
	matches, err := filepath.Glob(filepath.Join(dir,"duo-failed-format-*","disks","disk0s1"))
	if err != nil || len(matches) != 1 { t.Fatal(matches,err) }
	if st, err := os.Lstat(matches[0]); err != nil || st.Size()!=duoDiskSize { t.Fatal(st,err) }
	if err := duoFormatDisk(dir,func() error { return testDiskHeader(image) }); err != nil { t.Fatal(err) }
	if err := duoArchiveFailedDisk(dir); err == nil { t.Fatal("archived a ready disk") }
	if err := duoCheckDisk(image); err != nil { t.Fatal(err) }
}
