// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"bytes"
	"os"
	"path/filepath"
	"testing"
)

func layoutFixture(addr uint64, id byte, slide bool) []byte {
	b := make([]byte, 8192)
	copy(b, "dyld_v1")
	b[0x58] = id
	duoLE.PutUint32(b[16:], 0x200)
	duoLE.PutUint32(b[20:], 1)
	duoLE.PutUint64(b[0x200:], addr)
	duoLE.PutUint64(b[0x208:], 4096)
	duoLE.PutUint64(b[0x210:], 4096)
	duoLE.PutUint32(b[0x218:], 3)
	duoLE.PutUint32(b[0x21c:], 3)
	if slide {
		duoLE.PutUint32(b[0x138:], 0x240)
		duoLE.PutUint32(b[0x13c:], 1)
		copy(b[0x240:0x258], b[0x200:0x218])
		duoLE.PutUint64(b[0x258:], 0x300)
		duoLE.PutUint64(b[0x260:], 26)
		copy(b[0x270:0x278], b[0x218:0x220])
		duoLE.PutUint32(b[0x300:], 5)
		duoLE.PutUint32(b[0x304:], 4096)
		duoLE.PutUint32(b[0x308:], 1)
		duoLE.PutUint16(b[0x318:], 4088)
	}
	return b
}
func TestDuoLayout(t *testing.T) {
	dir := t.TempDir()
	b := layoutFixture(0x180000000, 1, false)
	sub := layoutFixture(0x180001000, 2, true)
	duoLE.PutUint32(b[0x188:], 0x340)
	duoLE.PutUint32(b[0x18c:], 1)
	b[0x340] = 2
	duoLE.PutUint64(b[0x350:], 4096)
	copy(b[0x358:], ".01")
	write := func(name string, data []byte) {
		t.Helper()
		if e := os.WriteFile(filepath.Join(dir, name), data, 0600); e != nil {
			t.Fatal(e)
		}
	}
	write(duoCacheBase, b)
	write(duoCacheBase+".01", sub)
	report, e := inspectDuoLayout(dir)
	if e != nil || report != (duoLayout{2, 2, 1, 1}) {
		t.Fatalf("%+v %v", report, e)
	}
	got, e := os.ReadFile(filepath.Join(dir, duoCacheBase+".01"))
	if e != nil || !bytes.Equal(got, sub) {
		t.Fatal("changed input")
	}
	sub[0x58] = 3
	write(duoCacheBase+".01", sub)
	if _, e = inspectDuoLayout(dir); e == nil {
		t.Fatal("accepted wrong UUID")
	}
	sub[0x58] = 2
	duoLE.PutUint64(sub[8184:], uint64(1)<<52)
	write(duoCacheBase+".01", sub)
	if _, e = inspectDuoLayout(dir); e == nil {
		t.Fatal("accepted cross-page chain")
	}
	duoLE.PutUint64(sub[8184:], 0)
	write(duoCacheBase+".01", sub)
	write(duoCacheBase+".02", sub)
	if _, e = inspectDuoLayout(dir); e == nil {
		t.Fatal("accepted unlisted subcache")
	}
	if e = os.Remove(filepath.Join(dir, duoCacheBase+".02")); e != nil {
		t.Fatal(e)
	}
	if e = os.Remove(filepath.Join(dir, duoCacheBase+".01")); e != nil {
		t.Fatal(e)
	}
	if _, e = inspectDuoLayout(dir); e == nil {
		t.Fatal("accepted missing subcache")
	}
}
