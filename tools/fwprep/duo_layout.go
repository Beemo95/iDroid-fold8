// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"sort"
)

// Read-only parser for the modern dyld cache header and mapping tables.
// Layout follows apple-oss-distributions/dyld/include/mach-o/dyld_cache_format.h.
var duoLE = binary.LittleEndian

type duoMapping struct {
	addr, size, off   uint64
	maxProt, initProt uint32
}
type duoLayout struct {
	Files, Mappings, SlideMappings, Pages uint64
}

func duoRead(r io.ReaderAt, length, off, size uint64) ([]byte, error) {
	if off > length || size > length-off || size > 4<<20 {
		return nil, fmt.Errorf("invalid file range %#x+%#x", off, size)
	}
	b := make([]byte, int(size))
	if _, err := r.ReadAt(b, int64(off)); err != nil {
		return nil, err
	}
	return b, nil
}

func duoTable(r io.ReaderAt, length, off, count, stride, limit uint64) ([]byte, error) {
	if count == 0 {
		return nil, nil
	}
	if off == 0 || count > limit {
		return nil, fmt.Errorf("invalid table at %#x count %d", off, count)
	}
	return duoRead(r, length, off, count*stride)
}

func duoSlide(r io.ReaderAt, length uint64, m duoMapping, off, size uint64) (uint64, error) {
	if size < 24 {
		return 0, fmt.Errorf("short slide info")
	}
	h, err := duoRead(r, length, off, 24)
	if err != nil {
		return 0, err
	}
	page, count := uint64(duoLE.Uint32(h[4:])), uint64(duoLE.Uint32(h[8:]))
	if duoLE.Uint32(h) != 5 || (page != 4096 && page != 16384) || m.size%page != 0 || count > m.size/page || count > (size-24)/2 || size > length-off {
		return 0, fmt.Errorf("invalid v5 slide header")
	}
	starts, err := duoRead(r, length, off+24, count*2)
	if err != nil {
		return 0, err
	}
	// Check every chain in its own mapped page; never change encoded pointers.
	buf := make([]byte, int(page))
	for i := uint64(0); i < count; i++ {
		start := uint64(duoLE.Uint16(starts[i*2:]))
		if start == 0xffff {
			continue
		}
		if start%8 != 0 || start > page-8 {
			return 0, fmt.Errorf("invalid v5 page start")
		}
		if _, err := r.ReadAt(buf, int64(m.off+i*page)); err != nil {
			return 0, err
		}
		for pos := start; ; {
			next := ((duoLE.Uint64(buf[pos:]) >> 52) & 0x7ff) * 8
			if next == 0 {
				break
			}
			if next > page-8-pos {
				return 0, fmt.Errorf("v5 chain crosses page")
			}
			pos += next
		}
	}
	return count, nil
}

func duoMappings(r io.ReaderAt, length uint64, h []byte) ([]duoMapping, duoLayout, error) {
	var report duoLayout
	if len(h) < 0x140 || !bytes.HasPrefix(h[:16], []byte("dyld_v1")) {
		return nil, report, fmt.Errorf("invalid cache header")
	}
	t, err := duoTable(r, length, uint64(duoLE.Uint32(h[16:])), uint64(duoLE.Uint32(h[20:])), 32, 4096)
	if err != nil || len(t) == 0 {
		return nil, report, fmt.Errorf("missing or invalid mappings: %v", err)
	}
	var maps []duoMapping
	for len(t) > 0 {
		m := duoMapping{duoLE.Uint64(t), duoLE.Uint64(t[8:]), duoLE.Uint64(t[16:]), duoLE.Uint32(t[24:]), duoLE.Uint32(t[28:])}
		if m.size == 0 || m.addr > ^uint64(0)-m.size || m.off > length || m.size > length-m.off || m.maxProt&^7 != 0 || m.initProt&^m.maxProt != 0 {
			return nil, report, fmt.Errorf("invalid mapping at %#x", m.addr)
		}
		maps = append(maps, m)
		t = t[32:]
	}
	report.Mappings = uint64(len(maps))
	t, err = duoTable(r, length, uint64(duoLE.Uint32(h[0x138:])), uint64(duoLE.Uint32(h[0x13c:])), 56, 4096)
	if err != nil {
		return nil, report, err
	}
	seen := map[uint64]bool{}
	for len(t) > 0 {
		addr, size, off := duoLE.Uint64(t), duoLE.Uint64(t[8:]), duoLE.Uint64(t[16:])
		found := false
		for _, m := range maps {
			if m.addr != addr || m.size != size || m.off != off || m.maxProt != duoLE.Uint32(t[48:]) || m.initProt != duoLE.Uint32(t[52:]) {
				continue
			}
			if seen[addr] {
				return nil, report, fmt.Errorf("duplicate slide mapping")
			}
			seen[addr] = true
			found = true
			if n := duoLE.Uint64(t[32:]); n != 0 {
				pages, e := duoSlide(r, length, m, duoLE.Uint64(t[24:]), n)
				if e != nil {
					return nil, report, fmt.Errorf("mapping %#x: %w", addr, e)
				}
				report.SlideMappings++
				report.Pages += pages
			}
			break
		}
		if !found {
			return nil, report, fmt.Errorf("slide mapping does not match plain mapping %#x", addr)
		}
		t = t[56:]
	}
	return maps, report, nil
}

func inspectDuoLayout(dir string) (duoLayout, error) {
	return inspectDuoLayoutIndex(dir, nil)
}

func inspectDuoLayoutIndex(dir string, index *[]duoFileMapping) (duoLayout, error) {
	var report duoLayout
	var fileMaps []duoFileMapping
	// Open only regular files and only the selected cache family.
	open := func(name string) (*os.File, uint64, error) {
		path := filepath.Join(dir, name)
		info, e := os.Lstat(path)
		if e != nil {
			return nil, 0, e
		}
		if !info.Mode().IsRegular() {
			return nil, 0, fmt.Errorf("not regular: %s", name)
		}
		f, e := os.Open(path)
		return f, uint64(info.Size()), e
	}
	main, n, err := open(duoCacheBase)
	if err != nil {
		return report, err
	}
	defer main.Close()
	h, err := duoRead(main, n, 0, 0x190)
	if err != nil {
		return report, err
	}
	maps, stats, err := duoMappings(main, n, h)
	if err != nil {
		return report, err
	}
	report = stats
	report.Files = 1
	for _, m := range maps { fileMaps = append(fileMaps, duoFileMapping{duoCacheBase,m}) }
	base := maps[0].addr
	for _, m := range maps {
		if m.addr < base {
			base = m.addr
		}
	}
	t, err := duoTable(main, n, uint64(duoLE.Uint32(h[0x188:])), uint64(duoLE.Uint32(h[0x18c:])), 56, 4096)
	if err != nil || len(t) == 0 {
		return report, fmt.Errorf("missing or invalid subcache catalog: %v", err)
	}
	listed := map[string]bool{duoCacheBase: true}
	for len(t) > 0 {
		end := bytes.IndexByte(t[24:56], 0)
		if end < 0 {
			return report, fmt.Errorf("unterminated subcache suffix")
		}
		name := duoCacheBase + string(t[24:24+end])
		if !duoCacheName.MatchString(name) || listed[name] {
			return report, fmt.Errorf("invalid or duplicate subcache: %s", name)
		}
		listed[name] = true
		vmoff := duoLE.Uint64(t[16:])
		if vmoff > ^uint64(0)-base {
			return report, fmt.Errorf("subcache offset overflow")
		}
		err = func() error {
			f, length, e := open(name)
			if e != nil {
				return e
			}
			defer f.Close()
			hdr, e := duoRead(f, length, 0, 0x140)
			if e != nil {
				return e
			}
			if !bytes.Equal(hdr[0x58:0x68], t[:16]) {
				return fmt.Errorf("subcache UUID mismatch")
			}
			mm, s, e := duoMappings(f, length, hdr)
			if e != nil {
				return e
			}
			low := mm[0].addr
			for _, m := range mm {
				if m.addr < low {
					low = m.addr
				}
			}
			if low != base+vmoff {
				return fmt.Errorf("subcache VM offset mismatch")
			}
			maps = append(maps, mm...)
			for _, m := range mm { fileMaps = append(fileMaps, duoFileMapping{name,m}) }
			report.Files++
			report.Mappings += s.Mappings
			report.SlideMappings += s.SlideMappings
			report.Pages += s.Pages
			return nil
		}()
		if err != nil {
			return report, fmt.Errorf("%s: %w", name, err)
		}
		t = t[56:]
	}
	entries, err := os.ReadDir(dir)
	if err != nil {
		return report, err
	}
	for _, e := range entries {
		if duoCacheName.MatchString(e.Name()) && !listed[e.Name()] {
			return report, fmt.Errorf("unlisted cache: %s", e.Name())
		}
	}
	sort.Slice(maps, func(i, j int) bool { return maps[i].addr < maps[j].addr })
	for i := 1; i < len(maps); i++ {
		if maps[i-1].addr+maps[i-1].size > maps[i].addr {
			return report, fmt.Errorf("overlapping VM mappings")
		}
	}
	if index != nil {
		sort.Slice(fileMaps, func(i,j int) bool { return fileMaps[i].addr < fileMaps[j].addr })
		*index = fileMaps
	}
	return report, nil
}
