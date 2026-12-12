/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package machine

import "core:encoding/json"
import "core:fmt"
import "core:os"
import "cons32:simulator/hostfile"

// One JSON object per captured frame, oldest first. Keep line buffers separate
// so a long trace doesn't need a second copy for concatenation.
gfx_profile_export :: proc(m: ^Machine, path: string) -> bool {
	last, ok := gfx_profile_read(m, 0)
	if !ok {
		fmt.eprintln("No Graphics V2 frame started during capture")
		return false
	}
	kept := last.kept
	gfx_profile_release(last)
	newline := [1]byte{10}
	parts := make([][]byte, 2 * kept)
	defer delete(parts)
	defer for i in 0 ..< int(kept) {
		delete(parts[2 * i])
	}
	for i in 0 ..< int(kept) {
		p, found := gfx_profile_read(m, kept - 1 - u32(i))
		if !found {
			return false
		}
		defer gfx_profile_release(p)
		data, err := json.marshal(p, json.Marshal_Options{spec = .JSON})
		if err != nil {
			fmt.eprintln("Could not encode Graphics V2 profile")
			return false
		}
		parts[2 * i] = data
		parts[2 * i + 1] = newline[:]
	}
	if err := hostfile.write_replace(path, ..parts); err != nil {
		fmt.eprintfln("%s: %s", path, os.error_string(err))
		return false
	}
	return true
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
