// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"bytes"
	"fmt"
	"os"
	"path/filepath"
	"sort"
)

const duoQuartzCore = "/System/Library/Frameworks/QuartzCore.framework/QuartzCore"

type duoFileMapping struct {
	name string
	duoMapping
}

// A validated address index is shared with the layout inspector. No guest mappings
// are installed and no firmware bytes are changed.
func duoFindMapping(index []duoFileMapping, addr, size uint64) (duoFileMapping, bool) {
	i := sort.Search(len(index), func(i int) bool { return index[i].addr > addr }) - 1
	if i < 0 || size == 0 {
		return duoFileMapping{}, false
	}
	m := index[i]
	delta := addr - m.addr
	return m, delta < m.size && size <= m.size-delta
}

// Verify the declared image's ARM64 Mach-O header, load-command boundaries,
// __TEXT ownership, install name, and the instruction sections containing the sites.
// The image argument contains only the header and load commands.
func verifyDuoText(image []byte, addr, size uint64, path string, sites []duoWordSite) error {
	u := duoLE
	if len(image) < 32 || u.Uint32(image) != 0xfeedfacf || u.Uint32(image[4:]) != 0x0100000c ||
		u.Uint32(image[12:]) != 6 || size < uint64(len(image)) || addr > ^uint64(0)-size {
		return fmt.Errorf("invalid ARM64 dylib header for %s", path)
	}
	count, n := uint64(u.Uint32(image[16:])), uint64(u.Uint32(image[20:]))
	if n != uint64(len(image)-32) || count > n/8 || count > 16384 {
		return fmt.Errorf("invalid Mach-O command table")
	}
	commands := image[32:]
	textCount, nameCount := 0, 0
	covered := make([]int, len(sites))
	for i := uint64(0); i < count; i++ {
		if len(commands) < 8 {
			return fmt.Errorf("truncated load command")
		}
		kind, length := u.Uint32(commands), uint64(u.Uint32(commands[4:]))
		if length < 8 || length%8 != 0 || length > uint64(len(commands)) {
			return fmt.Errorf("invalid load command size")
		}
		c := commands[:length]
		commands = commands[length:]
		switch kind {
		case 0xd: // LC_ID_DYLIB
			if len(c) < 24 {
				return fmt.Errorf("short dylib ID")
			}
			off := uint64(u.Uint32(c[8:]))
			if off < 24 || off >= length {
				return fmt.Errorf("invalid dylib ID offset")
			}
			end := bytes.IndexByte(c[off:], 0)
			if end < 0 || string(c[off:off+uint64(end)]) != path {
				return fmt.Errorf("Mach-O install name mismatch")
			}
			nameCount++
		case 0x19: // LC_SEGMENT_64
			if len(c) < 72 {
				return fmt.Errorf("short segment command")
			}
			ns := uint64(u.Uint32(c[64:]))
			if ns > (length-72)/80 || 72+ns*80 != length {
				return fmt.Errorf("invalid section table")
			}
			if string(bytes.TrimRight(c[8:24], "\x00")) != "__TEXT" {
				continue
			}
			textCount++
			segAddr, segSize := u.Uint64(c[24:]), u.Uint64(c[32:])
			if segAddr != addr || segSize != size || u.Uint32(c[60:])&4 == 0 {
				return fmt.Errorf("image text interval/protection mismatch")
			}
			for j := uint64(0); j < ns; j++ {
				s := c[72+j*80:]
				sa, sn := u.Uint64(s[32:]), u.Uint64(s[40:])
				if sa < addr || sa-addr > size || sn > size-(sa-addr) {
					return fmt.Errorf("section outside __TEXT")
				}
				if u.Uint32(s[64:])&0x80000400 == 0 {
					continue
				}
				for k, site := range sites {
					width := uint64(len(site.words))*4
					if width != 0 && site.addr >= sa && site.addr-sa < sn && width <= sn-(site.addr-sa) {
						covered[k]++
					}
				}
			}
		}
	}
	if len(commands) != 0 || textCount != 1 || nameCount != 1 {
		return fmt.Errorf("incomplete/duplicate Mach-O identity")
	}
	for i, n := range covered {
		if n != 1 {
			return fmt.Errorf("site %#x is not uniquely in an instruction section of %s", sites[i].addr, path)
		}
	}
	return nil
}

// The image text catalog uses file-relative path offsets in the main cache,
// while each Mach-O header is addressed through the validated VM index.
func inspectDuoImages(dir string, index []duoFileMapping, sites []duoWordSite) error {
	main, err := os.Open(filepath.Join(dir, duoCacheBase))
	if err != nil { return err }
	defer main.Close()
	info, err := main.Stat()
	if err != nil { return err }
	length := uint64(info.Size())
	h, err := duoRead(main, length, 0, 0x98)
	if err != nil { return err }
	rows, err := duoTable(main, length, duoLE.Uint64(h[0x88:]), duoLE.Uint64(h[0x90:]), 32, 65536)
	if err != nil || len(rows) == 0 {
		return fmt.Errorf("missing/invalid image text table: %v", err)
	}
	found := false
	for len(rows) != 0 {
		row := rows[:32]
		rows = rows[32:]
		off := uint64(duoLE.Uint32(row[28:]))
		if off >= length {
			return fmt.Errorf("image path outside cache")
		}
		p, err := duoRead(main, length, off, min(uint64(4096), length-off))
		if err != nil { return err }
		end := bytes.IndexByte(p, 0)
		if end <= 0 {
			return fmt.Errorf("invalid image path")
		}
		if string(p[:end]) != duoQuartzCore {
			continue
		}
		if found {
			return fmt.Errorf("duplicate QuartzCore image")
		}
		found = true
		addr, size := duoLE.Uint64(row[16:]), uint64(duoLE.Uint32(row[24:]))
		m, ok := duoFindMapping(index, addr, size)
		if !ok || m.initProt&4 == 0 || size < 32 {
			return fmt.Errorf("QuartzCore text outside executable mapping")
		}
		file, err := os.Open(filepath.Join(dir, m.name))
		if err != nil { return err }
		head, err := duoRead(file, m.off+m.size, m.off+addr-m.addr, 32)
		if err == nil {
			total := uint64(32)+uint64(duoLE.Uint32(head[20:]))
			if total > size {
				err = fmt.Errorf("QuartzCore commands exceed text")
			} else {
				var data []byte
				data, err = duoRead(file, m.off+m.size, m.off+addr-m.addr, total)
				if err == nil { err = verifyDuoText(data, addr, size, duoQuartzCore, sites) }
			}
		}
		file.Close()
		if err != nil { return err }
	}
	if !found {
		return fmt.Errorf("QuartzCore absent from image text catalog")
	}
	return nil
}
