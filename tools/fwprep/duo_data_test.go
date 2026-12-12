// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestDuoDataDirs(t *testing.T) {
	root := t.TempDir()
	if err := duoPrepareDataDirs(root); err != nil {
		t.Fatal(err)
	}
	for _, rel := range []string{"private/var/mobile/Library/Preferences", "private/var/containers/Data/System", "private/var/root/Library/Caches", "private/var/logs/CrashReporter"} {
		if _, err := duoDirectory(root, rel, false); err != nil {
			t.Fatal(err)
		}
	}
	for rel, mode := range map[string]os.FileMode{"private/var/tmp": 0777 | os.ModeSticky, "private/var/keybags": 0700} {
		st, err := os.Stat(filepath.Join(root, rel))
		if err != nil || st.Mode()&(os.ModePerm|os.ModeSticky) != mode {
			t.Fatalf("mode %s: %v %v", rel, st, err)
		}
	}
	p := filepath.Join(root, "private/var/mobile/Library/Preferences/existing.plist")
	if err := os.WriteFile(p, []byte("keep"), 0600); err != nil {
		t.Fatal(err)
	}
	tz := filepath.Join(root, "private/var/db/timezone/localtime")
	if target, err := os.Readlink(tz); err != nil || target != "/usr/share/zoneinfo/UTC" {
		t.Fatalf("timezone: %q %v", target, err)
	}
	if err := os.Remove(tz); err != nil {
		t.Fatal(err)
	}
	if err := os.Symlink("/usr/share/zoneinfo/Asia/Seoul", tz); err != nil {
		t.Fatal(err)
	}
	if err := duoPrepareDataDirs(root); err != nil {
		t.Fatal(err)
	}
	if b, err := os.ReadFile(p); err != nil || string(b) != "keep" {
		t.Fatalf("existing data changed: %q %v", b, err)
	}
	if target, err := os.Readlink(tz); err != nil || target != "/usr/share/zoneinfo/Asia/Seoul" {
		t.Fatalf("existing timezone changed: %q %v", target, err)
	}
	if _, err := os.Stat(filepath.Join(root, "private/var/.data-volume")); !os.IsNotExist(err) {
		t.Fatal("unexpected formatted-data marker")
	}
}

func TestDuoDataRejectsSymlink(t *testing.T) {
	root, outside := t.TempDir(), t.TempDir()
	if _, err := duoDirectory(root, "private/var", true); err != nil {
		t.Fatal(err)
	}
	if err := os.Symlink(outside, filepath.Join(root, "private/var/tmp")); err != nil {
		t.Fatal(err)
	}
	if err := duoPrepareDataDirs(root); err == nil {
		t.Fatal("accepted symlink")
	}
	if files, err := os.ReadDir(outside); err != nil || len(files) != 0 {
		t.Fatal("wrote outside root")
	}
}
