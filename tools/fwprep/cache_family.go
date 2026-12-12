// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"fmt"
	"os"
	"path/filepath"
	"strings"
)

const legacyCacheBase = "dyld_shared_cache_arm64e"
const duoCacheBase = "dyld_shared_cache_arm64e_x1"

// A family matches its main file or a dot-separated companion, never another architecture.
func cacheFamily(name, base string) bool {
	return name == base || strings.HasPrefix(name, base+".")
}

// Legacy transforms must never run against an x1-only cache or a directory without a main file.
func requireLegacyCache(dir string) error {
	info, err := os.Stat(filepath.Join(dir, legacyCacheBase))
	if err != nil {
		return fmt.Errorf("legacy cache main file required (Duo x1 is not supported by cache preparation): %w", err)
	}
	if !info.Mode().IsRegular() {
		return fmt.Errorf("legacy cache main file is not a regular file")
	}
	return nil
}
