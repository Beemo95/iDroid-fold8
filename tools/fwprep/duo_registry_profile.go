// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"fmt"
	"strings"
)

const duoRegistryVersion = "v68-1\n"

// The Duo identity must be an exact pair; do not treat a mismatched tree as D27.
func duoRegistrySelection(model, board string) (bool, error) {
	m := model == duoDevice
	b := strings.EqualFold(board, duoBoard)
	if m != b {
		return false, fmt.Errorf("inconsistent Duo device tree: %q / %q", model, board)
	}
	return m, nil
}

// Only profile-backed hardware IDs are filled in. In particular do not copy
// the D27 serial number, regulatory model or activation/fuse state to Duo.
func duoRegistryFill(name string) (uint32, bool) {
	switch name {
	case "chip-id":
		return 0x8160, true
	case "board-id":
		return 0x0e, true
	default:
		return 0, false
	}
}
