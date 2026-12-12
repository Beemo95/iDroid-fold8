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
