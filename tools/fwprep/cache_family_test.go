// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestCacheFamilies(t *testing.T) {
	for _, n := range []string{legacyCacheBase, legacyCacheBase+".01", legacyCacheBase+".54.dylddata"} {
		if !cacheFamily(n, legacyCacheBase) || cacheFamily(n, duoCacheBase) { t.Fatal(n) }
	}
	for _, n := range []string{duoCacheBase, duoCacheBase+".01", duoCacheBase+".symbols"} {
		if cacheFamily(n, legacyCacheBase) || !cacheFamily(n, duoCacheBase) { t.Fatal(n) }
	}
	dir := t.TempDir()
	if err := os.WriteFile(filepath.Join(dir, duoCacheBase), []byte("raw"), 0600); err != nil { t.Fatal(err) }
	if requireLegacyCache(dir) == nil { t.Fatal("x1-only cache accepted by legacy path") }
	if err := os.WriteFile(filepath.Join(dir, legacyCacheBase), []byte("raw"), 0600); err != nil { t.Fatal(err) }
	if err := requireLegacyCache(dir); err != nil { t.Fatal(err) }
}
