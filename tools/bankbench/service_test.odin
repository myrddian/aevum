/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package bankbench

import "core:testing"

// Two clocks before the first beat, 16 beats, no gaps. Byte 0 is
// readable at tick 3. A dual-read byte bank is still busy through tick 17.
@(test)
critical_beat :: proc(t: ^testing.T) {
	p := Policy{wait = 2, latency = 1, restart = true}
	s := Schedule{policy = p, design = .Split}
	d := Schedule{policy = p, design = .Dual}
	request := stage([]u32{0}, []u32{0}, false)
	serve(&s, request)
	serve(&d, request)
	testing.expect(t, s.now == 4 && s.read_on_write == 1)
	testing.expect(t, d.now == 19 && d.blocked == 15)
	serve(&s, stage([]u32{127}, nil, false))
	testing.expect(t, s.now == 19 && s.dependencies == 17)
}

@(test)
map_pair_and_gap :: proc(t: ^testing.T) {
	s := Schedule{policy = {wait = 2, latency = 2, restart = true, gap = 2}}
	// Bytes 31 and 32 span beats 3 and 4, with two gap ticks in between.
	serve(&s, stage([]u32{31}, []u32{0}, true))
	testing.expect(t, s.dependencies == 9 && s.now == 11)
	testing.expect(t, s.burst.end == 24)
	drain(&s)
	testing.expect(t, s.drain == 13)
	// A second line cannot start while the first remains outstanding.
	serve(&s, stage([]u32{255}, []u32{1, 2}, true))
	// Map words 127 and 128 both hash to bank zero, requiring two rounds.
	testing.expect(t, s.drain == 37 && s.now == 54 && s.reads == 3)
}

@(test)
wide_ports :: proc(t: ^testing.T) {
	s := Schedule{policy = {wait = 0, latency = 1, restart = true}, design = .Wide}
	start_fill(&s, 0, false)
	// Two distinct halfwords target the same bank. A write uses one port.
	two := stage([]u32{512, 520}, nil, false)
	serve(&s, two)
	testing.expect(t, s.now == 2 && s.blocked == 1 && s.read_on_write == 2)
	drain(&s)
	serve(&s, two)
	testing.expect(t, s.now == 17 && s.reads == 2)
}

@(test)
reject_bad_records :: proc(t: ^testing.T) {
	r: Refills
	init_paths(&r)
	testing.expect(t, record(&r, []u32{0x0101_0101, 0}) == 0)
	testing.expect(t, record(&r, []u32{0x0101_0101, 0, 1}) == 0)
	testing.expect(t, record(&r, []u32{0x0101_0101, 0, 0}) == 3)
	testing.expect(t, record(&r, []u32{0xe000_0000}) == 1)
	testing.expect(t, record(&r, []u32{0xffff_ffff}) == 0)
	testing.expect(t, r.issued == 1 && r.input == 1 && r.barriers == 1)
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
