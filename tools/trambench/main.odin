/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package trambench

import "core:fmt"
import "core:mem"
import "core:os"

// The header contains the input, map and VRAM sizes in bytes, in host byte order.
valid_size :: proc(size, minimum, maximum: u32) -> bool {
	return size >= minimum && size <= maximum && size & (size - 1) == 0
}

report :: proc(r: ^Replay, frame: u32) {
	for &s, index in r.spaces {
		for &c in s.caches {
			a := c.stats
			fmt.printfln("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", frame, index,
			             1 << c.shift, 1 + int(c.two_way), int(c.hints),
			             s.loaded, s.samples, a.probes, a.misses, a.prefetched, a.invalidated)
			c.stats = {}
		}
		s.loaded, s.samples = 0, 0
	}
}

run :: proc(words: []u32) -> bool {
	if len(words) < 7 || words[0] != 0x54524101 || len(words) != int(words[1]) ||
	   !valid_size(words[2], 65536, 1048576) || !valid_size(words[3], 16384, 262144) ||
	   !valid_size(words[4], 16777216, 268435456) {
		fmt.eprintln("Invalid TRAM trace v1 header or length")
		return false
	}
	r: Replay
	init(&r, words[2], words[3], words[4])
	defer destroy(&r)
	fmt.println("frame,space,line,ways,hints,loaded,samples,probes,misses,prefetched,invalidated")
	frame: u32
	started := false
	for i := 5; i < len(words); {
		if words[i] == 0x30000000 && i + 1 < len(words) {
			if started {
				report(&r, frame)
			}
			frame = words[i + 1]
			started = true
			i += 2
			continue
		}
		n := consume(&r, words[i:], u32(i))
		if n == 0 || (!started && words[i] >> 28 != 7) {
			fmt.eprintfln("frame %d word %d (0x%x): malformed, scratch or stale/unmapped source",
			              frame, i, words[i])
			return false
		}
		i += n
	}
	if started {
		report(&r, frame)
	}
	return started
}

main :: proc() {
	if len(os.args) != 2 {
		fmt.eprintln("Usage: cons32-trambench FILE.tram")
		os.exit(2)
	}
	data, err := os.read_entire_file(os.args[1], context.allocator)
	if err != nil {
		fmt.eprintln(os.args[1], os.error_string(err))
		os.exit(1)
	}
	defer delete(data)
	if len(data) % 4 != 0 || !run(mem.slice_ptr(cast(^u32)raw_data(data), len(data) / 4)) {
		fmt.eprintln("Cannot replay", os.args[1])
		os.exit(1)
	}
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
