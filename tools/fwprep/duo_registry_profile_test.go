// SPDX-License-Identifier: GPL-3.0-or-later
package main

import "testing"

func TestDuoRegistrySelection(t *testing.T) {
	for _, tc := range []struct {
		model, board string
		duo, invalid bool
	}{
		{duoDevice, duoBoard, true, false},
		{duoDevice, "v68ap", true, false},
		{duoDevice, "D27AP", false, true},
		{"iPhone14,7", duoBoard, false, true},
		{"iPhone14,7", "D27AP", false, false},
		{"Watch7,1", "N207sAP", false, false},
		{"", "", false, false},
	} {
		got, err := duoRegistrySelection(tc.model, tc.board)
		if got != tc.duo || (err != nil) != tc.invalid {
			t.Fatalf("%+v: %v, %v", tc, got, err)
		}
	}
}

func TestDuoRegistryFill(t *testing.T) {
	for name, expected := range map[string]uint32{"chip-id": 0x8160, "board-id": 0x0e} {
		if got, ok := duoRegistryFill(name); !ok || got != expected {
			t.Fatalf("%s: %#x %v", name, got, ok)
		}
	}
	for _, name := range []string{"serial-number", "mlb-serial-number", "regulatory-model-number", "model-number", "effective-production-status-ap", "sepfw-loaded"} {
		if _, ok := duoRegistryFill(name); ok {
			t.Fatalf("unexpected placeholder %s", name)
		}
	}
}
