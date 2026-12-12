// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"fmt"
	"os"
	"path/filepath"
	"strings"
)

// Walk only real directories inside the fresh extracted root. Never follow an
// absolute guest symlink as a host path. The extraction must be exclusive.
func duoDirectory(root, rel string, create bool) (string, error) {
	if !filepath.IsLocal(rel) || filepath.Clean(rel) != rel || rel == "." {
		return "", fmt.Errorf("invalid guest directory %q", rel)
	}
	current := root
	parts := append([]string{""}, strings.Split(rel, string(filepath.Separator))...)
	for _, part := range parts {
		current = filepath.Join(current, part)
		info, err := os.Lstat(current)
		if os.IsNotExist(err) && create && part != "" {
			if err = os.Mkdir(current, 0755); err != nil {
				return "", err
			}
			info, err = os.Lstat(current)
		}
		if err != nil {
			return "", err
		}
		if !info.IsDir() {
			return "", fmt.Errorf("not a real guest directory: %s", current)
		}
	}
	return current, nil
}

func duoRegular(root, rel string) (string, error) {
	dir, err := duoDirectory(root, filepath.Dir(rel), false)
	if err != nil {
		return "", err
	}
	p := filepath.Join(dir, filepath.Base(rel))
	info, err := os.Lstat(p)
	if err != nil {
		return "", err
	}
	if !info.Mode().IsRegular() {
		return "", fmt.Errorf("not a regular guest file: %s", p)
	}
	return p, nil
}

// Resolve only guest executable paths inside an exclusively owned extracted root.
// An absolute link is relative to the guest's root, not the Android host.
// Do not use this for identity, status, registry, or output paths.
func duoGuestExecutable(root, rel string) (string, error) {
	if !filepath.IsLocal(rel) || filepath.Clean(rel) != rel || rel == "." {
		return "", fmt.Errorf("invalid guest executable %q", rel)
	}
	st, err := os.Lstat(root)
	if err != nil { return "", err }
	if !st.IsDir() { return "", fmt.Errorf("not a real guest root: %s", root) }
	pending := strings.Split(rel, "/")
	resolved := []string{}
	links := 0
	for len(pending) > 0 {
		part := pending[0]
		pending = pending[1:]
		switch part {
		case "", ".":
			continue
		case "..":
			if len(resolved) == 0 { return "", fmt.Errorf("guest link traverses above root: %s", rel) }
			resolved = resolved[:len(resolved)-1]
			continue
		}
		candidate := filepath.Join(root, filepath.Join(resolved...), part)
		st, err := os.Lstat(candidate)
		if err != nil { return "", fmt.Errorf("guest executable %s: %w", rel, err) }
		if st.Mode()&os.ModeSymlink != 0 {
			links++
			if links > 32 { return "", fmt.Errorf("guest executable link loop: %s", rel) }
			target, err := os.Readlink(candidate)
			if err != nil { return "", err }
			if target == "" { return "", fmt.Errorf("empty guest link: %s", candidate) }
			if strings.HasPrefix(target, "/") { resolved = resolved[:0] }
			pending = append(strings.Split(target, "/"), pending...)
			continue
		}
		if len(pending) != 0 && !st.IsDir() {
			return "", fmt.Errorf("not a guest directory: %s", candidate)
		}
		if len(pending) == 0 {
			if !st.Mode().IsRegular() || st.Mode().Perm()&0111 == 0 {
				return "", fmt.Errorf("not a regular guest executable: %s", candidate)
			}
			return candidate, nil
		}
		resolved = append(resolved, part)
	}
	return "", fmt.Errorf("guest executable resolves to a directory: %s", rel)
}

// Only the pinned profile may be written by the experimental root preparer.
// The values come from the reference profile, not from the Android host.
func duoIdentityText(target, version, build string) (string, error) {
	if target != "V68" || version != duoVersion || build != duoBuild {
		return "", fmt.Errorf("unexpected Duo identity: %q %q %q", target, version, build)
	}
	return "machine=" + duoDevice + "\nboard=" + duoBoard + "\ntarget_type=V68\nhostname=iPhone\nos_version=" + duoVersion + "\nos_build=" + duoBuild + "\nkern_version=Darwin Kernel Version 27.2.0: Tue Oct 13 23:50:12 PDT 2026; root:xnu-13432.52.2~7/RELEASE_ARM64_T8160\npanel_width=1398\npanel_height=2034\npanel_ppi=460\n", nil
}
