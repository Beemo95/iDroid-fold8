// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"flag"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"

	"github.com/blacktop/go-plist"
)

// Read the pinned firmware directly from the local IPSW. The output is a fresh
// inspection directory, not an installable root. No system volume or Data volume
// is created and no cache code is rewritten.
func duoStage(args []string) error {
	return duoStageMode(args, false, false)
}

func duoPrepareRoot(args []string) error {
	return duoStageMode(args, true, false)
}

func duoInstall(args []string) error {
	return duoStageMode(args, true, true)
}

func duoStageMode(args []string, fullRoot, install bool) error {
	command := "duo-stage"
	if fullRoot { command = "duo-prepare-root" }
	if install { command = "duo-install" }
	fl := flag.NewFlagSet(command, flag.ContinueOnError)
	ipsw := fl.String("ipsw", "", "local iPhone19,4 24B91034 restore archive")
	out := fl.String("out", "", "new output directory (must not exist)")
	socket := fl.String("ipsw-socket", "", "private Unix socket receiving a seekable IPSW descriptor")
	kernel := fl.String("ikernel", "", "ikernel executable for duo-install")
	if err := fl.Parse(args); err != nil { return err }
	if (*ipsw == "") == (*socket == "") || *out == "" || fl.NArg() != 0 ||
		install != (*kernel != "") {
		return fmt.Errorf("%s requires exactly one IPSW source (-ipsw or -ipsw-socket), -out, and -ikernel only for duo-install", command)
	}
	var source *os.File
	var err error
	if *socket != "" {
		source, err = receiveFirmwareFD(*socket)
	} else {
		source, err = os.Open(*ipsw)
	}
	if err != nil { return err }
	defer source.Close()
	stat, err := source.Stat()
	if err != nil { return err }
	if !stat.Mode().IsRegular() || stat.Size() != duoIPSWSize {
		return fmt.Errorf("expected a regular %s %s IPSW of %d bytes", duoDevice, duoBuild, duoIPSWSize)
	}
	members := []ipswMember{
		{deviceTreeDir + duoTree, duoTreeSize, false},
		{duoCryptex, duoCryptexSize, true},
		{duoSystem, duoSystemSize, true},
		{"BuildManifest.plist", duoManifestSize, false},
	}
	a, err := parseLocalIPSW(source, stat.Size(), members)
	if err != nil { return err }
	manifestReader, err := a.members["BuildManifest.plist"].Open()
	if err != nil { return err }
	raw, err := io.ReadAll(io.LimitReader(manifestReader, int64(duoManifestSize)+1))
	manifestReader.Close()
	if err != nil { return err }
	if uint64(len(raw)) != duoManifestSize { return fmt.Errorf("manifest size mismatch") }
	var manifest struct {
		ProductBuildVersion string
		ProductVersion string
		SupportedProductTypes []string
	}
	if _, err = plist.Unmarshal(raw, &manifest); err != nil { return err }
	productOK := false
	for _, product := range manifest.SupportedProductTypes {
		if product == duoDevice { productOK = true }
	}
	if !productOK || manifest.ProductBuildVersion != duoBuild || manifest.ProductVersion != duoVersion {
		return fmt.Errorf("manifest does not match the pinned Duo product/build/version")
	}
	tree, err := a.tree()
	if err != nil { return err }
	payload := tree
	if len(payload) > 0 && payload[0] == 0x30 {
		payload, err = im4pPayload(payload)
		if err != nil { return err }
	}
	dt, err := parseDT(payload)
	if err != nil { return err }
	model, _ := dt.prop("model")
	board, _ := dt.prop("compatible")
	if cstr(model) != duoDevice || !strings.EqualFold(cstr(board), duoBoard) {
		return fmt.Errorf("unexpected device tree identity: %q / %q", cstr(model), cstr(board))
	}
	// Refuse an existing output, including symlinks; no RemoveAll on any path.
	if err := os.Mkdir(*out, 0700); err != nil { return err }
	if err := os.WriteFile(filepath.Join(*out, duoTree), tree, 0600); err != nil { return err }
	if err := os.WriteFile(filepath.Join(*out, "BuildManifest.plist"), raw, 0600); err != nil { return err }
	if fullRoot {
		if err := duoExtractRoot(a, *out, dt); err != nil { return err }
		if !install { return nil }
		step("duo-format-data")
		if err := duoBootCmd([]string{"-root", filepath.Join(*out, "root"), "-ikernel", *kernel}, false); err != nil {
			return err
		}
		step("done")
		return nil
	}
	section, size, err := a.section(duoCryptex)
	if err != nil { return err }
	img, err := openImageSource(filepath.Join(*out, duoCryptex), section, size)
	if err != nil { return err }
	defer img.Close()
	cacheDir := filepath.Join(*out, "cache")
	step("duo-cache-extract")
	if err := extract(img, "System/Library/Caches/com.apple.dyld", cacheDir, nil, progressBytes); err != nil { return err }
	if err := inspectDuoCache(cacheDir); err != nil { return err }
	step("duo-inspection-complete")
	fmt.Println("Raw Duo cache inspected; not bootable, no code patches applied.")
	return nil
}
