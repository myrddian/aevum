/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package machine

import "core:fmt"
import "core:mem"
import "core:os"
import "cons32:simulator/hostfile"
import cpu "cons32:simulator/bindings"

// A trace needs every LOAD and intervening write, so never export a partial history.
// The optional storage belongs to the command-line caller for one uninterrupted run.
tram_trace_start :: proc(m: ^Machine, path: string) -> ([]u32, bool) {
	if path == "" {
		return nil, true
	}
	if m.gfx_profile == nil {
		fmt.eprintln("--tram-trace requires --gfx-profile on Graphics V2")
		return nil, false
	}
	words, err := make([]u32, 64 * 1024 * 1024)
	if err != nil {
		fmt.eprintln("Could not allocate 256 MiB for TRAM trace")
		return nil, false
	}
	cpu.cons32_gfx_profile_trace(m.gfx_profile, raw_data(words), u32(len(words)))
	return words, true
}

tram_trace_stop :: proc(m: ^Machine, words: []u32) {
	if len(words) != 0 {
		cpu.cons32_gfx_profile_trace(m.gfx_profile, nil, 0)
		delete(words)
	}
}

tram_trace_export :: proc(words: []u32, path: string) -> bool {
	if path == "" {
		return true
	}
	if words[1] == 0 {
		fmt.eprintln("TRAM trace exceeded 256 MiB. Reduce the capture interval.")
		return false
	}
	if err := hostfile.write_replace(path, mem.slice_to_bytes(words[:words[1]])); err != nil {
		fmt.eprintfln("%s: %s", path, os.error_string(err))
		return false
	}
	return true
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
