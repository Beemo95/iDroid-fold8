// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"bytes"
	"encoding/binary"
	"encoding/hex"
	"fmt"
	"os"
	"path/filepath"
	"regexp"
)

type duoWordSite struct {
	addr uint64
	words []uint32
}

// Original instructions only, including the software-renderer landing site.
// Source: Duo fork's testdata/quartzcore-24B91034.json and quartzcore_v68_test.go.
// This is a read-only assertion, not a verified runtime patch.
var duoSites = []duoWordSite{
	{0x18428d57c, []uint32{0xdac1a7fe, 0xa9be4ff4}},
	{0x18463bc0c, []uint32{0xdac1a7fe, 0xa9be4ff4, 0xa9017bfd}},
	{0x1845f3bcc, []uint32{0xdac1a7fe, 0xd10103ff, 0xa90157f6}},
}
var duoCacheName = regexp.MustCompile(`^dyld_shared_cache_arm64e_x1(\.[0-9]+(\.dyld[a-z]+)?)?$`)

func inspectDuoCache(dir string) error {
	main, err := os.Open(filepath.Join(dir, duoCacheBase))
	if err != nil { return err }
	var hdr [0x98]byte
	_, err = main.ReadAt(hdr[:], 0)
	main.Close()
	if err != nil { return err }
	if !bytes.HasPrefix(hdr[:16], []byte("dyld_v1")) || hex.EncodeToString(hdr[0x58:0x68]) != duoCacheUUID {
		return fmt.Errorf("Duo cache header/UUID does not match %s", duoBuild)
	}
	var index []duoFileMapping
	report, err := inspectDuoLayoutIndex(dir, &index)
	if err != nil { return err }
	if err := inspectDuoImages(dir,index,duoSites); err != nil { return err }
	if err := inspectDuoWords(dir, duoSites); err != nil { return err }
	fmt.Printf("Duo raw cache: %d files, %d mappings, %d slide-v5 mappings, %d slide pages\n", report.Files, report.Mappings, report.SlideMappings, report.Pages)
	return nil
}

func inspectDuoWords(dir string, sites []duoWordSite) error {
	entries, err := os.ReadDir(dir)
	if err != nil { return err }
	seen := make([]int, len(sites))
	for _, entry := range entries {
		if !duoCacheName.MatchString(entry.Name()) { continue }
		if entry.Type()&os.ModeSymlink != 0 || !entry.Type().IsRegular() {
			return fmt.Errorf("not a regular cache file: %s", entry.Name())
		}
		err := func() error {
			file, err := os.Open(filepath.Join(dir, entry.Name()))
			if err != nil { return err }
			defer file.Close()
			info, err := file.Stat()
			if err != nil { return err }
			var head [32]byte
			if _, err := file.ReadAt(head[:], 0); err != nil { return err }
			if !bytes.HasPrefix(head[:16], []byte("dyld_v1")) { return fmt.Errorf("invalid dyld header") }
			u := binary.LittleEndian
			off, count := uint64(u.Uint32(head[16:])), uint64(u.Uint32(head[20:]))
			length := uint64(info.Size())
			if off > length || count > 4096 || count > (length-off)/32 {
				return fmt.Errorf("invalid mapping table")
			}
			for i := uint64(0); i < count; i++ {
				var mapping [32]byte
				if _, err := file.ReadAt(mapping[:], int64(off+i*32)); err != nil { return err }
				addr, size, fileoff := u.Uint64(mapping[:]), u.Uint64(mapping[8:]), u.Uint64(mapping[16:])
				if fileoff > length || size > length-fileoff { return fmt.Errorf("mapping outside file") }
				for j, site := range sites {
					if site.addr < addr || site.addr-addr >= size { continue }
					delta := site.addr-addr
					n := uint64(len(site.words))*4
					if n > size-delta || u.Uint32(mapping[28:])&4 == 0 {
						return fmt.Errorf("site %#x outside executable mapping", site.addr)
					}
					data := make([]byte, int(n))
					if _, err := file.ReadAt(data, int64(fileoff+delta)); err != nil { return err }
					for k, word := range site.words {
						if u.Uint32(data[k*4:]) != word {
							return fmt.Errorf("original instruction mismatch at %#x", site.addr+uint64(k)*4)
						}
					}
					seen[j]++
				}
			}
			return nil
		}()
		if err != nil { return fmt.Errorf("%s: %w", entry.Name(), err) }
	}
	for i, count := range seen {
		if count != 1 { return fmt.Errorf("site %#x has %d mappings, expected 1", sites[i].addr, count) }
	}
	return nil
}
