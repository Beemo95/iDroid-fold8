// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"fmt"
	"os"
	"path/filepath"
)

// Prepare only the shared runtime directory layout. No guest executable is
// run, no existing user files are changed, and no disk or setup state is faked.
// Run on an exclusively owned extracted Duo root, before any guest starts.
func duoPrepareDataDirs(root string) error {
	dirs := []string{
		"private/var/tmp", "private/var/vm", "private/var/boot",
		"private/var/containers/Shared/SystemGroup", "private/var/containers/Data/System",
		"private/var/containers/Bundle/Application", "private/var/mobile/Library/Preferences",
		"private/var/mobile/Library/Caches", "private/var/mobile/Media",
		"private/var/root/Library/Preferences", "private/var/root/Library/Caches",
		"private/var/db/timezone", "private/var/run/lockdown", "private/var/logs/CrashReporter",
		"private/var/installd/Library/Caches", "private/var/keybags",
	}
	for _, rel := range dirs {
		if _, err := duoDirectory(root, rel, true); err != nil {
			return fmt.Errorf("Data directory %s: %w", rel, err)
		}
	}
	// Only real directories returned by the checked walker receive mode changes.
	for _, d := range []struct {
		rel  string
		mode os.FileMode
	}{{"private/var/tmp", 0777 | os.ModeSticky}, {"private/var/keybags", 0700}} {
		p, err := duoDirectory(root, d.rel, false)
		if err != nil {
			return err
		}
		if err := os.Chmod(p, d.mode); err != nil {
			return err
		}
	}
	tz, err := duoDirectory(root, "private/var/db/timezone", false)
	if err != nil {
		return err
	}
	localtime := filepath.Join(tz, "localtime")
	if _, err := os.Lstat(localtime); os.IsNotExist(err) {
		// A guest absolute symlink; never resolve or follow it in the host.
		return os.Symlink("/usr/share/zoneinfo/UTC", localtime)
	} else if err != nil {
		return err
	}
	return nil
}
