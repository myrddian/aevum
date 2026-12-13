/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package bankbench

import "core:fmt"

Refills :: struct {
	paths: [3 * len(POLICIES)]Schedule,
	issued, stages, setup, input, maps, barriers: u64,
}

init_paths :: proc(r: ^Refills) {
	r^ = {}
	policies := POLICIES
	for &path, i in r.paths {
		path.policy = policies[i / 3]
		path.design = Design(i % 3)
	}
}

finish_frame :: proc(r: ^Refills, id: u32) {
	for &s in r.paths {
		drain(&s)
		names := [Design]string{.Split = "split", .Dual = "dual", .Wide = "wide"}
		fmt.printfln("%d,%s,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
		             id, s.policy.label, names[s.design], r.issued, r.stages, r.setup, r.input, r.maps, r.barriers,
		             s.reads, r.stages * (s.policy.latency - 1), s.dependencies, s.blocked,
		             s.drain, s.read_on_write, s.now)
	}
}

covers :: proc(addresses, lines: []u32, is_map: bool) -> bool {
	for line in lines {
		found := false
		for address in addresses {
			if line == address >> 7 || line == (address + u32(is_map)) >> 7 {
				found = true
				break
			}
		}
		if !found {
			return false
		}
	}
	return true
}

issue :: proc(r: ^Refills, addresses, lines: []u32, is_map: bool) {
	if len(addresses) == 0 {
		return
	}
	request := stage(addresses, lines, is_map)
	for &path in r.paths {
		serve(&path, request)
	}
	r.stages += 1
}

Decoded :: struct {
	input, maps, ilines, mlines: []u32,
}

decode_instruction :: proc(words: []u32, out: ^Decoded) -> int {
	if len(words) == 0 {
		return 0
	}
	h := words[0]
	fop, mode := (h >> 16) & 15, (h >> 20) & 15
	if fop > 4 || mode > 2 || (mode == 2 && fop != 1) {
		return 0
	}
	a, b := int(h & 15), int((h >> 4) & 15)
	i, m := int((h >> 24) & 15), int(h >> 28)
	is, ms := (h >> 8) & 15, (h >> 12) & 15
	end := 1 + a + b + i + m
	if end > len(words) || i > int(is) || m > 2 * int(ms) {
		return 0
	}
	if (fop == 0 || fop == 4) && (mode != 0 || is != 0 || ms != 0) {
		return 0
	}
	if (fop != 2 && ms != 0) || (fop == 2 && is > ms) {
		return 0
	}
	input, maps := words[1:1 + a], words[1 + a:1 + a + b]
	ilines, mlines := words[1 + a + b:end - m], words[end - m:end]
	if !valid(input, is, false) || !valid(maps, ms, true) ||
	   !covers(input, ilines, false) || !covers(maps, mlines, true) {
		return 0
	}
	out^ = {input, maps, ilines, mlines}
	return end
}

instruction :: proc(r: ^Refills, words: []u32) -> int {
	d: Decoded
	end := decode_instruction(words, &d)
	if end == 0 {
		return 0
	}
	issue(r, d.maps, d.mlines, true)
	issue(r, d.input, d.ilines, false)
	r.input += u64(len(d.ilines))
	r.maps += u64(len(d.mlines))
	r.issued += 1
	for &s in r.paths {
		s.now += 1
	}
	return end
}

record :: proc(r: ^Refills, words: []u32) -> int {
	h := words[0]
	if h == 0xe000_0000 {
		r.barriers += 1
		for &s in r.paths {
			drain(&s)
		}
		return 1
	}
	if h & 0xffc0_0000 == 0xf000_0000 {
		r.setup += 1
		for &s in r.paths {
			start_fill(&s, h & 0x1f_ffff, h & 0x20_0000 != 0)
			drain(&s)
		}
		return 1
	}
	return instruction(r, words)
}

run_refills :: proc(words: []u32) -> bool {
	if len(words) < 4 || int(words[1]) != len(words) || words[2] != 0xffff_ffff {
		return false
	}
	fmt.println("frame,policy,layout,issued,stages,setup,input,map,barriers,reads,latency," +
	            "dependency,blocked,drain,overlap,clocks")
	r: Refills
	frame := words[3]
	init_paths(&r)
	for i := 4; i < len(words); {
		if words[i] == 0xffff_ffff && i + 1 < len(words) {
			finish_frame(&r, frame)
			init_paths(&r)
			frame = words[i + 1]
			i += 2
			continue
		}
		n := record(&r, words[i:])
		if n == 0 {
			fmt.eprintfln("Invalid refill trace in frame %d at word %d", frame, i)
			return false
		}
		i += n
	}
	finish_frame(&r, frame)
	return true
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
