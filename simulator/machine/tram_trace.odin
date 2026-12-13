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
tram_trace_start :: proc(m: ^Machine, path: string, kind: string) -> ([]u32, bool) {
	if path == "" {
		return nil, true
	}
	if m.gfx_profile == nil {
		fmt.eprintln("TRAM tracing requires --gfx-profile on Graphics V2")
		return nil, false
	}
	mib := 256 if kind == "--tram-trace" else 512
	words, err := make([]u32, mib * 1024 * 1024 / size_of(u32))
	if err != nil {
		fmt.eprintfln("Could not allocate %d MiB for TRAM trace", mib)
		return nil, false
	}
	if kind == "--refill-trace" {
		cpu.cons32_gfx_profile_refills(m.gfx_profile, raw_data(words), u32(len(words)))
	} else if kind == "--bank-trace" {
		cpu.cons32_gfx_profile_banks(m.gfx_profile, raw_data(words), u32(len(words)))
	} else {
		cpu.cons32_gfx_profile_trace(m.gfx_profile, raw_data(words), u32(len(words)))
	}
	return words, true
}

tram_trace_stop :: proc(m: ^Machine, words: []u32) {
	if len(words) != 0 {
		cpu.cons32_gfx_profile_trace(m.gfx_profile, nil, 0)
		cpu.cons32_gfx_profile_banks(m.gfx_profile, nil, 0)
		delete(words)
	}
}

tram_trace_export :: proc(words: []u32, path: string) -> bool {
	if path == "" {
		return true
	}
	if words[1] == 0 {
		fmt.eprintln("TRAM trace exceeded its buffer. Reduce the capture interval.")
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
