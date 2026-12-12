// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"encoding/binary"
	"os"
	"path/filepath"
	"testing"
)

func TestDuoReadOnlyWords(t *testing.T) {
	dir := t.TempDir()
	name := filepath.Join(dir, duoCacheBase+".01")
	b := make([]byte, 256)
	copy(b, "dyld_v1")
	u := binary.LittleEndian
	u.PutUint32(b[16:], 32)
	u.PutUint32(b[20:], 1)
	u.PutUint64(b[32:], 0x1000)
	u.PutUint64(b[40:], 64)
	u.PutUint64(b[48:], 128)
	u.PutUint32(b[60:], 5)
	u.PutUint32(b[128:], 0xdac1a7fe)
	sites := []duoWordSite{{0x1000, []uint32{0xdac1a7fe}}}
	if err := os.WriteFile(name,b,0600); err != nil { t.Fatal(err) }
	if err := inspectDuoWords(dir,sites); err != nil { t.Fatal(err) }
	got, err := os.ReadFile(name)
	if err != nil || string(got) != string(b) { t.Fatal("inspection changed source") }
	if err := os.WriteFile(filepath.Join(dir,duoCacheBase+".02"),b,0600); err != nil { t.Fatal(err) }
	if inspectDuoWords(dir,sites) == nil { t.Fatal("accepted duplicate mapping") }
	if err := os.Remove(filepath.Join(dir,duoCacheBase+".02")); err != nil { t.Fatal(err) }
	u.PutUint32(b[128:],0)
	if err := os.WriteFile(name,b,0600); err != nil { t.Fatal(err) }
	if inspectDuoWords(dir,sites) == nil { t.Fatal("accepted incorrect original word") }
	u.PutUint32(b[128:],0xdac1a7fe)
	u.PutUint32(b[60:],1)
	if err := os.WriteFile(name,b,0600); err != nil { t.Fatal(err) }
	if inspectDuoWords(dir,sites) == nil { t.Fatal("accepted non-executable mapping") }
}
