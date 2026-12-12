// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
	"fmt"
	"os"
	"path/filepath"
)

// Empty persona manifest uses the same first-restore schema as prepareData.
// Never write setup-complete, migration-success or activation records.
const duoPersona = `<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>UsePersonaManifestVersion</key><integer>1</integer>
<key>UsePersonaGenerationID</key><integer>1</integer>
<key>UserPersonaDictionary</key><dict/>
</dict></plist>
`

// Run only under exclusive ownership of the prepared guest root.
func duoPrepareFirstBoot(root string) error {
	dir, err := duoDirectory(root, "private/var/keybags", false)
	if err != nil {
		return err
	}
	path := filepath.Join(dir, "persona.kb")
	f, err := os.OpenFile(path, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if os.IsExist(err) {
		st, e := os.Lstat(path)
		if e != nil {
			return e
		}
		if !st.Mode().IsRegular() || st.Size() == 0 {
			return fmt.Errorf("invalid existing persona manifest")
		}
		return nil
	}
	if err != nil {
		return err
	}
	_, err = f.WriteString(duoPersona)
	if err == nil {
		err = f.Sync()
	}
	closeErr := f.Close()
	if err != nil {
		return err
	}
	return closeErr
}
