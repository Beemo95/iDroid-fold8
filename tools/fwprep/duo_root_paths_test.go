// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestDuoRootPaths(t *testing.T) {
	root, outside := t.TempDir(), t.TempDir()
	if _, err := duoDirectory(root, "private/preboot/Cryptexes/OS", true); err != nil {
		t.Fatal(err)
	}
	if err := os.Symlink(outside, filepath.Join(root, "escape")); err != nil {
		t.Fatal(err)
	}
	for _, p := range []string{"escape/new", "../outside", "/tmp", "private/../escape", "."} {
		if _, err := duoDirectory(root, p, true); err == nil {
			t.Fatalf("accepted %s", p)
		}
	}
	if _, err := os.Stat(filepath.Join(outside, "new")); !os.IsNotExist(err) {
		t.Fatal("wrote outside")
	}
	d, err := duoDirectory(root, "sbin", true)
	if err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(d, "launchd"), []byte("fixture"), 0600); err != nil {
		t.Fatal(err)
	}
	if _, err := duoRegular(root, "sbin/launchd"); err != nil {
		t.Fatal(err)
	}
	if err := os.Symlink(filepath.Join(d, "launchd"), filepath.Join(d, "alias")); err != nil {
		t.Fatal(err)
	}
	if _, err := duoRegular(root, "sbin/alias"); err == nil {
		t.Fatal("accepted symlink")
	}
}

func TestDuoIdentityText(t *testing.T) {
	s, err := duoIdentityText("V68", duoVersion, duoBuild)
	if err != nil {
		t.Fatal(err)
	}
	for _, field := range []string{"machine=iPhone19,4\n", "board=V68AP\n", "os_build=24B91034\n", "panel_width=1398\n", "panel_height=2034\n", "panel_ppi=460\n", "RELEASE_ARM64_T8160\n"} {
		if !strings.Contains(s, field) {
			t.Fatalf("missing %s", field)
		}
	}
	for _, a := range [][3]string{{"D27", duoVersion, duoBuild}, {"V68", "27.2", duoBuild}, {"V68", duoVersion, "24B156"}} {
		if _, err := duoIdentityText(a[0], a[1], a[2]); err == nil {
			t.Fatalf("accepted %v", a)
		}
	}
}

func TestDuoGuestExecutable(t *testing.T) {
	root, outside := t.TempDir(), t.TempDir()
	for _, dir := range []string{"sbin", "System", "private/preboot/Cryptexes/OS/sbin"} {
		if _, err := duoDirectory(root, dir, true); err != nil { t.Fatal(err) }
	}
	want := filepath.Join(root, "private/preboot/Cryptexes/OS/sbin/newfs_apfs")
	if err := os.WriteFile(want, []byte("fixture"), 0755); err != nil { t.Fatal(err) }
	for _, link := range [][2]string{
		{"System/Cryptexes", "/private/preboot/Cryptexes"},
		{"sbin/newfs_apfs", "/System/Cryptexes/OS/sbin/newfs_apfs"},
		{"sbin/relative", "../System/Cryptexes/OS/sbin/newfs_apfs"},
		{"sbin/loop", "loop"},
		{"sbin/escape", "../../outside"},
		{"sbin/host", filepath.Join(outside, "host-tool")},
		{"sbin/directory", "/System"},
		{"sbin/broken", "/not-present"},
		{"sbin/notexec", "/plain"},
	} {
		if err := os.Symlink(link[1], filepath.Join(root, link[0])); err != nil { t.Fatal(err) }
	}
	if err := os.WriteFile(filepath.Join(outside, "host-tool"), []byte("host"), 0755); err != nil { t.Fatal(err) }
	if err := os.WriteFile(filepath.Join(root, "plain"), []byte("fixture"), 0600); err != nil { t.Fatal(err) }
	for _, rel := range []string{"sbin/newfs_apfs", "sbin/relative", "private/preboot/Cryptexes/OS/sbin/newfs_apfs"} {
		got, err := duoGuestExecutable(root, rel)
		if err != nil || got != want { t.Fatalf("%s: %s %v", rel, got, err) }
	}
	for _, rel := range []string{"sbin/loop","sbin/escape","sbin/host","sbin/directory","sbin/broken","sbin/notexec","../outside","/bin/sh"} {
		if got, err := duoGuestExecutable(root, rel); err == nil { t.Fatalf("accepted %s -> %s", rel, got) }
	}
	if _, err := duoRegular(root, "sbin/newfs_apfs"); err == nil { t.Fatal("strict metadata check unexpectedly follows symlinks") }
}
