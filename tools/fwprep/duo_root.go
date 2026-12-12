// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"fmt"
	"os"
	"path/filepath"

	"github.com/blacktop/go-plist"
	"github.com/blacktop/go-apfs/types"
)

// Make an isolated, inspectable System/OS Cryptex tree. This is deliberately
// not the legacy install path: no D27 code patches, guest jobs or
// Data-volume formatting may be applied before the V68 runtime is ready.
func duoExtractRoot(a *localIPSW, out string, dt *dtNode) error {
	root := filepath.Join(out, "root")
	if err := os.Mkdir(root, 0700); err != nil {
		return err
	}
	if err := os.WriteFile(filepath.Join(out, "duo-status.txt"), []byte("INCOMPLETE: not bootable\n"), 0600); err != nil {
		return err
	}
	extractVolume := func(name, dest string, skip func(string) bool) error {
		r, size, err := a.section(name)
		if err != nil {
			return err
		}
		img, err := openImageSource(filepath.Join(out, name), r, size)
		if err != nil {
			return err
		}
		defer img.Close()
		return extract(img, "", dest, skip, progressBytes)
	}
	// Check the cryptex root before spending storage and time extracting System.
	// The same validated reader is used for the later full extraction.
	if err := func() error {
		r, size, err := a.section(duoCryptex)
		if err != nil { return err }
		img, err := openImageSource(filepath.Join(out, duoCryptex), r, size)
		if err != nil { return err }
		defer img.Close()
		reader, err := img.reader()
		if err != nil { return err }
		fmt.Printf("diagnostic Duo OS cryptex APFS hash: %s\n", reader.SealHashDescription())
		_, err = reader.ReadDirID(types.ROOT_DIR_INO_NUM)
		return err
	}(); err != nil {
		return fmt.Errorf("Duo OS cryptex preflight: %w", err)
	}
	step("duo-system")
	if err := extractVolume(duoSystem, root, func(rel string) bool { return rel == ".file" }); err != nil {
		return fmt.Errorf("Duo system: %w", err)
	}
	// Extract only into real directories. Do not follow a guest's absolute links
	// or replace an existing cryptex extracted from the System image.
	parent, err := duoDirectory(root, "private/preboot/Cryptexes", true)
	if err != nil {
		return err
	}
	osRoot := filepath.Join(parent, "OS")
	if err := os.Mkdir(osRoot, 0755); err != nil {
		return fmt.Errorf("Duo cryptex destination must be new: %w", err)
	}
	step("duo-cryptex")
	if err := extractVolume(duoCryptex, osRoot, nil); err != nil {
		return fmt.Errorf("Duo OS cryptex: %w", err)
	}
	step("duo-root-check")
	cache, err := duoDirectory(osRoot, "System/Library/Caches/com.apple.dyld", false)
	if err != nil {
		return err
	}
	if err := inspectDuoCache(cache); err != nil {
		return err
	}
	if _, err := duoRegular(root, "sbin/launchd"); err != nil {
		return fmt.Errorf("Duo launchd: %w", err)
	}
	svPath, err := duoRegular(root, "System/Library/CoreServices/SystemVersion.plist")
	if err != nil {
		return err
	}
	raw, err := os.ReadFile(svPath)
	if err != nil {
		return err
	}
	var sv struct {
		ProductVersion string
		ProductBuildVersion string
	}
	if _, err := plist.Unmarshal(raw, &sv); err != nil {
		return err
	}
	target, _ := dt.prop("target-type")
	identity, err := duoIdentityText(cstr(target), sv.ProductVersion, sv.ProductBuildVersion)
	if err != nil {
		return err
	}
	identityDir, err := duoDirectory(root, "System/Library/Caches", false)
	if err != nil {
		return err
	}
	identityDir = filepath.Join(identityDir, "idroid")
	if err := os.Mkdir(identityDir, 0755); err != nil {
		return fmt.Errorf("Duo identity directory must be new: %w", err)
	}
	if err := os.WriteFile(filepath.Join(identityDir, identityFile), []byte(identity), 0600); err != nil {
		return err
	}
	step("duo-registry")
	rawTree, err := os.ReadFile(filepath.Join(out, duoTree))
	if err != nil {
		return err
	}
	if err := writeRegistry(identityDir, dt, rawTree); err != nil {
		return fmt.Errorf("Duo registry: %w", err)
	}
	step("duo-data-dirs")
	if err := duoPrepareDataDirs(root); err != nil {
		return fmt.Errorf("Duo Data layout: %w", err)
	}
	if err := duoPrepareFirstBoot(root); err != nil {
		return fmt.Errorf("Duo first boot: %w", err)
	}
	if err := os.WriteFile(filepath.Join(out, "duo-status.txt"), []byte(duoRootPrepared), 0600); err != nil {
		return err
	}
	step("duo-root-prepared")
	fmt.Println("Duo root, registry and Data directories prepared; use explicit duo-format-data before experimental duo-launch.")
	return nil
}
