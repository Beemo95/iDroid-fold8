// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestDuoFirstBoot(t *testing.T) {
	root := t.TempDir()
	dir, err := duoDirectory(root, "private/var/keybags", true)
	if err != nil {
		t.Fatal(err)
	}
	if err := duoPrepareFirstBoot(root); err != nil {
		t.Fatal(err)
	}
	path := filepath.Join(dir, "persona.kb")
	b, err := os.ReadFile(path)
	if err != nil || string(b) != duoPersona {
		t.Fatalf("manifest: %v", err)
	}
	if err := os.WriteFile(path, []byte("existing"), 0600); err != nil {
		t.Fatal(err)
	}
	if err := duoPrepareFirstBoot(root); err != nil {
		t.Fatal(err)
	}
	b, err = os.ReadFile(path)
	if err != nil || string(b) != "existing" {
		t.Fatal("overwrote persona", err)
	}
	for _, rel := range []string{"private/var/mobile/Library/Preferences/com.apple.purplebuddy.plist", "private/var/mobile/Library/Preferences/com.apple.migration.plist"} {
		if _, err := os.Lstat(filepath.Join(root, rel)); !os.IsNotExist(err) {
			t.Fatal("unexpected setup record", rel, err)
		}
	}
}

func TestDuoFirstBootRejectsSymlink(t *testing.T) {
	root, outside := t.TempDir(), t.TempDir()
	dir, err := duoDirectory(root, "private/var/keybags", true)
	if err != nil {
		t.Fatal(err)
	}
	target := filepath.Join(outside, "manifest")
	if err := os.Symlink(target, filepath.Join(dir, "persona.kb")); err != nil {
		t.Fatal(err)
	}
	if err := duoPrepareFirstBoot(root); err == nil {
		t.Fatal("accepted symlink")
	}
	if _, err := os.Lstat(target); !os.IsNotExist(err) {
		t.Fatal("external write", err)
	}
}
