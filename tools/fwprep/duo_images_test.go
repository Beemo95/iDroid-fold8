// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"os"
	"path/filepath"
	"testing"
)

func duoTestImage(addr uint64, size uint64) []byte {
	nameLen := (24+len(duoQuartzCore)+1+7)&^7
	b := make([]byte, 32+152+nameLen)
	u := duoLE
	u.PutUint32(b, 0xfeedfacf)
	u.PutUint32(b[4:], 0x0100000c)
	u.PutUint32(b[12:], 6)
	u.PutUint32(b[16:], 2)
	u.PutUint32(b[20:], uint32(len(b)-32))
	c := b[32:]
	u.PutUint32(c, 0x19)
	u.PutUint32(c[4:], 152)
	copy(c[8:], "__TEXT")
	u.PutUint64(c[24:], addr)
	u.PutUint64(c[32:], size)
	u.PutUint32(c[60:], 5)
	u.PutUint32(c[64:], 1)
	s := c[72:]
	copy(s, "__text")
	copy(s[16:], "__TEXT")
	u.PutUint64(s[32:], addr+0x400)
	u.PutUint64(s[40:], 0x100)
	u.PutUint32(s[64:], 0x80000400)
	c = c[152:]
	u.PutUint32(c, 0xd)
	u.PutUint32(c[4:], uint32(nameLen))
	u.PutUint32(c[8:], 24)
	copy(c[24:], duoQuartzCore)
	return b
}

func TestDuoImageOwnership(t *testing.T) {
	const addr = uint64(0x184000000)
	const size = uint64(4096)
	sites := []duoWordSite{{addr+0x400, []uint32{1,2}}}
	b := duoTestImage(addr, size)
	if err := verifyDuoText(b,addr,size,duoQuartzCore,sites); err != nil { t.Fatal(err) }
	for _, bad := range []uint64{addr,addr+0x4fc,addr+size} {
		if err := verifyDuoText(b,addr,size,duoQuartzCore,[]duoWordSite{{bad,[]uint32{1,2}}}); err == nil {
			t.Fatalf("accepted site %#x outside code",bad)
		}
	}
	duoLE.PutUint32(b[32+72+64:],0)
	if verifyDuoText(b,addr,size,duoQuartzCore,sites) == nil { t.Fatal("accepted non-instruction section") }
	b = duoTestImage(addr,size)
	b[32+152+24] = 'X'
	if verifyDuoText(b,addr,size,duoQuartzCore,sites) == nil { t.Fatal("accepted wrong install name") }
	b = duoTestImage(addr,size)
	duoLE.PutUint32(b[36:],0)
	if verifyDuoText(b,addr,size,duoQuartzCore,sites) == nil { t.Fatal("accepted invalid command size") }
}

func TestDuoImageCatalog(t *testing.T) {
	const addr = uint64(0x184000000)
	const size = uint64(4096)
	dir := t.TempDir()
	main := make([]byte,4096)
	duoLE.PutUint64(main[0x88:],0x100)
	duoLE.PutUint64(main[0x90:],1)
	duoLE.PutUint64(main[0x110:],addr)
	duoLE.PutUint32(main[0x118:],uint32(size))
	duoLE.PutUint32(main[0x11c:],0x200)
	copy(main[0x200:],duoQuartzCore)
	sub := make([]byte,size)
	copy(sub,duoTestImage(addr,size))
	write := func(name string,b []byte) {
		t.Helper()
		if err := os.WriteFile(filepath.Join(dir,name),b,0600); err != nil { t.Fatal(err) }
	}
	write(duoCacheBase,main)
	write(duoCacheBase+".01",sub)
	index := []duoFileMapping{{duoCacheBase+".01",duoMapping{addr,size,0,5,5}}}
	sites := []duoWordSite{{addr+0x400,[]uint32{1}}}
	if err := inspectDuoImages(dir,index,sites); err != nil { t.Fatal(err) }
	index[0].initProt = 1
	if inspectDuoImages(dir,index,sites) == nil { t.Fatal("accepted non-executable mapping") }
	index[0].initProt = 5
	duoLE.PutUint32(main[0x11c:],4096)
	write(duoCacheBase,main)
	if inspectDuoImages(dir,index,sites) == nil { t.Fatal("accepted out of file path") }
}
