// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"context"
	"encoding/binary"
	"flag"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"time"
)

const duoDiskSize int64 = 128 << 30
const duoRootPrepared = "SYSTEM_CRYPTEX_REGISTRY_DATA_DIRS_PREPARED: not bootable; disk formatting/runtime pending\n"
const duoDiskReady = "newfs_apfs exited successfully; NXSB header checked; boot unverified\n"

// Header sanity only, not an APFS filesystem consistency check.
func duoCheckDisk(path string) error {
	st, err := os.Lstat(path)
	if err != nil {
		return err
	}
	if !st.Mode().IsRegular() || st.Size() != duoDiskSize {
		return fmt.Errorf("unexpected disk image type or length")
	}
	f, err := os.Open(path)
	if err != nil {
		return err
	}
	defer f.Close()
	var h [48]byte
	if _, err := f.ReadAt(h[:], 0); err != nil {
		return err
	}
	bs := uint64(binary.LittleEndian.Uint32(h[36:40]))
	blocks := binary.LittleEndian.Uint64(h[40:48])
	if string(h[32:36]) != "NXSB" || bs < 4096 || bs > 65536 || bs&(bs-1) != 0 || blocks == 0 || blocks > uint64(st.Size())/bs {
		return fmt.Errorf("invalid APFS container header")
	}
	return nil
}

func duoExactFile(path, want string) error {
	st, err := os.Lstat(path)
	if err != nil {
		return err
	}
	if !st.Mode().IsRegular() || st.Size() != int64(len(want)) {
		return fmt.Errorf("unexpected file: %s", path)
	}
	b, err := os.ReadFile(path)
	if err != nil {
		return err
	}
	if string(b) != want {
		return fmt.Errorf("unexpected contents: %s", path)
	}
	return nil
}

// Only a fresh image is formatted; keep failures for inspection. A valid-looking
// header alone is not evidence that a prior formatter completed successfully.
func duoFormatDisk(dir string, format func() error) error {
	disks, err := duoDirectory(dir, "disks", true)
	if err != nil {
		return err
	}
	image, marker := filepath.Join(disks, "disk0s1"), filepath.Join(disks, "duo-format-ready")
	if _, err := os.Lstat(marker); err == nil {
		if err := duoExactFile(marker, duoDiskReady); err != nil {
			return err
		}
		return duoCheckDisk(image)
	} else if !os.IsNotExist(err) {
		return err
	}
	f, err := os.OpenFile(image, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		return fmt.Errorf("create fresh disk (existing images are never reformatted): %w", err)
	}
	err = f.Truncate(duoDiskSize)
	closeErr := f.Close()
	if err != nil {
		return err
	}
	if closeErr != nil {
		return closeErr
	}
	if err := format(); err != nil {
		return fmt.Errorf("formatter failed; disk retained for diagnosis: %w", err)
	}
	if err := duoCheckDisk(image); err != nil {
		return err
	}
	m, err := os.OpenFile(marker, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		return err
	}
	_, err = m.WriteString(duoDiskReady)
	if err == nil {
		err = m.Sync()
	}
	closeErr = m.Close()
	if err != nil {
		return err
	}
	return closeErr
}

// Archive an unpublished failed disk by rename under the operation lock.
func duoArchiveFailedDisk(dir string) error {
	disks := filepath.Join(dir, "disks")
	st, err := os.Lstat(disks)
	if os.IsNotExist(err) { return nil }
	if err != nil { return err }
	if !st.IsDir() { return fmt.Errorf("not a real failed disk directory") }
	if _, err := os.Lstat(filepath.Join(disks, "duo-format-ready")); err == nil {
		return fmt.Errorf("refusing to archive a disk with a ready marker")
	} else if !os.IsNotExist(err) { return err }
	st, err = os.Lstat(filepath.Join(disks, "disk0s1"))
	if err != nil { return err }
	if !st.Mode().IsRegular() || st.Size() != duoDiskSize { return fmt.Errorf("unexpected failed disk type or length") }
	archive, err := os.MkdirTemp(dir, "duo-failed-format-")
	if err != nil { return err }
	if err := os.Rename(disks, filepath.Join(archive, "disks")); err != nil {
		_ = os.Remove(archive)
		return err
	}
	fmt.Printf("diagnostic retained failed disk: %s\n", archive)
	return nil
}

func duoBootCmd(args []string, launch bool) error {
	fl := flag.NewFlagSet("duo-format-data", flag.ContinueOnError)
	if launch {
		fl = flag.NewFlagSet("duo-launch", flag.ContinueOnError)
	}
	rootArg := fl.String("root", "", "prepared Duo root")
	kernelArg := fl.String("ikernel", "", "ikernel executable")
	retry := fl.Bool("retry-failed-disk", false, "archive an unpublished failed disk and create a new one")
	if err := fl.Parse(args); err != nil {
		return err
	}
	if *rootArg == "" || *kernelArg == "" || fl.NArg() != 0 || (launch && *retry) {
		return fmt.Errorf("-root and -ikernel required")
	}
	root, err := filepath.Abs(*rootArg)
	if err != nil {
		return err
	}
	root, err = filepath.EvalSymlinks(root)
	if err != nil {
		return err
	}
	if filepath.Base(root) != "root" {
		return fmt.Errorf("expected the root directory from duo-prepare-root")
	}
	dir := filepath.Dir(root)
	if err := duoExactFile(filepath.Join(dir, "duo-status.txt"), duoRootPrepared); err != nil {
		return err
	}
	identity, err := duoRegular(root, "System/Library/Caches/idroid/identity")
	if err != nil {
		return err
	}
	want, err := duoIdentityText("V68", duoVersion, duoBuild)
	if err != nil {
		return err
	}
	if err := duoExactFile(identity, want); err != nil {
		return err
	}
	kernel, err := filepath.Abs(*kernelArg)
	if err != nil {
		return err
	}
	lock := filepath.Join(dir, "duo-operation.lock")
	l, err := os.OpenFile(lock, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		return fmt.Errorf("Duo operation already active or interrupted: %w", err)
	}
	defer os.Remove(lock)
	l.Close()
	if launch {
		disks, err := duoDirectory(dir, "disks", false)
		if err != nil {
			return err
		}
		if err := duoExactFile(filepath.Join(disks, "duo-format-ready"), duoDiskReady); err != nil {
			return err
		}
		if err := duoCheckDisk(filepath.Join(disks, "disk0s1")); err != nil {
			return err
		}
		cmd := exec.Command(kernel, "--duo-experimental", "--root", root, "--log", "load,missing", "/sbin/launchd")
		cmd.Dir, cmd.Stdout, cmd.Stderr = dir, os.Stdout, os.Stderr
		return cmd.Run()
	}
	formatter, err := duoGuestExecutable(root, "sbin/newfs_apfs")
	if err != nil { return err }
	guestFormatter, err := filepath.Rel(root, formatter)
	if err != nil { return err }
	guestFormatter = "/" + filepath.ToSlash(guestFormatter)
	fmt.Printf("diagnostic Duo formatter: /sbin/newfs_apfs -> %s\n", guestFormatter)
	if err := duoPrepareFirstBoot(root); err != nil {
		return err
	}
	if *retry {
		if err := duoArchiveFailedDisk(dir); err != nil { return err }
	}
	return duoFormatDisk(dir, func() error {
		scratch, err := os.MkdirTemp(dir, "duo-format-scratch-")
		if err != nil {
			return err
		}
		ctx, cancel := context.WithTimeout(context.Background(), 15*time.Minute)
		defer cancel()
		cmd := exec.CommandContext(ctx, kernel, "--duo-experimental", "--root", root, "--scratch", scratch, "--panel-port", "0", "--log", "load,missing", guestFormatter, "-C", "-v", "System", "/dev/disk0s1")
		// Never share a non-append parent stderr with ikernel's independently
		// reopened append descriptor. Retain the full log in the stage.
		logFile, err := os.CreateTemp(dir, "duo-formatter-*.log")
		if err != nil { return err }
		logPath := logFile.Name()
		if err := logFile.Close(); err != nil { return err }
		logFile, err = os.OpenFile(logPath, os.O_WRONLY|os.O_APPEND, 0600)
		if err != nil { return err }
		cmd.Dir, cmd.Stdout, cmd.Stderr = dir, os.Stdout, logFile
		fmt.Printf("diagnostic Duo formatter log: %s\n", logFile.Name())
		runErr := cmd.Run()
		_ = logFile.Close()
		if runErr != nil {
			// Copy a bounded tail to the normal firmware log for existing sharing UI.
			if f, e := os.Open(logFile.Name()); e == nil {
				if st, e := f.Stat(); e == nil {
					off := max(int64(0), st.Size()-(64<<10))
					_, _ = f.Seek(off, 0)
					tail, _ := io.ReadAll(io.LimitReader(f, 64<<10))
					fmt.Fprintf(os.Stderr, "Duo formatter log tail:\n%s\n", tail)
				}
				_ = f.Close()
			}
			return fmt.Errorf("%v (scratch retained: %s; log: %s)", runErr, scratch, logFile.Name())
		}
		return os.RemoveAll(scratch)
	})
}
