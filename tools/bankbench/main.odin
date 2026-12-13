/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package bankbench

import "core:fmt"
import "core:mem"
import "core:os"

Replay :: struct {
	spaces: [2]Space,
	fetches: [3]u64,
}

valid :: proc(addresses: []u32, samples: u32, is_map: bool) -> bool {
	if samples > 4 || samples < u32(len(addresses)) || (samples == 0) != (len(addresses) == 0) {
		return false
	}
	for address, i in addresses {
		if address >= 0x1000_0000 - u32(is_map) {
			return false
		}
		for earlier in addresses[:i] {
			if address == earlier {
				return false
			}
		}
	}
	return true
}

consume :: proc(r: ^Replay, words: []u32) -> int {
	if len(words) == 0 {
		return 0
	}
	header := words[0]
	op, mode := (header >> 16) & 15, header >> 20
	if op < 1 || op > 3 || mode > 2 || (op != 1 && mode == 2) {
		return 0
	}
	input, maps := int(header & 15), int((header >> 4) & 15)
	is, ms := (header >> 8) & 15, (header >> 12) & 15
	n := 1 + input + maps
	if n > len(words) || (op != 2 && maps != 0) || (op == 2 && is > ms) {
		return 0
	}
	a, b := words[1:1 + input], words[1 + input:n]
	if !valid(a, is, false) || !valid(b, ms, true) {
		return 0
	}
	r.fetches[op - 1] += 1
	measure(&r.spaces[0], false, a, is)
	measure(&r.spaces[1], true, b, ms)
	return n
}

report :: proc(r: ^Replay, frame: u32) {
	for &s, index in r.spaces {
		for &t in s.trials {
			l := t.layout
			for ports in 1 ..= 2 {
				total, conflicts, above_two, worst := u64(0), u64(0), u64(0), 0
				for count, depth in t.counts.rounds {
					if count == 0 {
						continue
					}
					rounds := (depth + ports - 1) / ports
					total += count * u64(rounds)
					conflicts += count * u64(rounds > 1)
					above_two += count * u64(rounds > 2)
					worst = max(worst, rounds)
				}
				fmt.printfln("%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
				             frame, index, l.banks, 1 << l.shift, l.skew, ports,
				             r.fetches[0], r.fetches[1], r.fetches[2], s.samples,
				             s.active, s.unique, t.counts.words, total, conflicts, above_two, worst)
			}
			t.counts = {}
		}
		s.samples, s.active, s.unique = 0, 0, 0
	}
	r.fetches = {}
}

run :: proc(words: []u32) -> bool {
	if len(words) > 0 && words[0] == 0x5246_4c01 {
		return run_refills(words)
	}
	if len(words) < 4 || words[0] != 0x424e4b01 || int(words[1]) != len(words) {
		return false
	}
	r: Replay
	r.spaces[0].trials = layouts(false)
	r.spaces[1].trials = layouts(true)
	defer delete(r.spaces[0].trials)
	defer delete(r.spaces[1].trials)
	fmt.println("frame,space,banks,bytes,xor,ports,tex,tile,spr,samples,active,distinct," +
	            "words,rounds,conflicts,above_two,worst")
	started := false
	frame: u32
	for i := 2; i < len(words); {
		if words[i] == 0xffff_ffff && i + 1 < len(words) {
			if started {
				report(&r, frame)
			}
			frame = words[i + 1]
			started = true
			i += 2
			continue
		}
		if !started {
			return false
		}
		n := consume(&r, words[i:])
		if n == 0 {
			fmt.eprintfln("Invalid FETCH in frame %d at word %d", frame, i)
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
	if len(os.args) == 4 && os.args[1] == "--groups" {
		if !group_files(os.args[2], os.args[3]) {
			fmt.eprintln("Cannot replay refill trace with group metadata", os.args[2], os.args[3])
			os.exit(1)
		}
		return
	}
	if len(os.args) != 2 {
		fmt.eprintln("Usage: cons32-bankbench FILE.bnk | FILE.rfl | --groups FILE.rfl FILE.grp")
		os.exit(2)
	}
	data, err := os.read_entire_file(os.args[1], context.allocator)
	if err != nil {
		fmt.eprintln(os.args[1], os.error_string(err))
		os.exit(1)
	}
	defer delete(data)
	if len(data) % 4 != 0 || !run(mem.slice_ptr(cast(^u32)raw_data(data), len(data) / 4)) {
		fmt.eprintln("Cannot replay grouped bank trace", os.args[1])
		os.exit(1)
	}
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
