/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package bankbench

import "core:testing"

@(test)
registered_groups :: proc(t: ^testing.T) {
	hits := []u32{0x10101, 0, 0x10101, 1, 0x10101, 2, 0x10101, 3, 0xe000_0000}
	r: Group_Replay
	init_groups(&r)
	testing.expect(t, group_command(&r, hits, []u32{4, 1, 0}) == len(hits))
	for &p in r.paths {
		if p.service.policy.label == "registered" {
			// A read issued at t retires at t+3. With two slots the third
			// launch waits until tick 3. Three slots sustain one per tick.
			expected := u64(12) if p.mode.slots == 1 else u64(7) if p.mode.slots == 2 else u64(6)
			testing.expect(t, p.service.now == expected)
		}
	}
	init_groups(&r)
	testing.expect(t, group_command(&r, hits, []u32{4, 1, 1}) == len(hits))
	testing.expect(t, r.isolated == 4)
	for &p in r.paths {
		testing.expect(t, p.service.now == 4 * (p.service.policy.latency + 1))
	}
}

@(test)
tile_dependencies :: proc(t: ^testing.T) {
	// TILE followed by an ALU-only word in each group.
	words := []u32{0x21111, 2, 0, 0, 0x21111, 3, 2, 0, 0xe000_0000}
	r: Group_Replay
	init_groups(&r)
	testing.expect(t, group_command(&r, words, []u32{2, 2, 0}) == len(words))
	for &p in r.paths {
		if p.service.policy.label == "registered" {
			// Two map launches, two dependent reads, TILE retires at 5/6,
			// ALU words queue behind both TILE results and retire at 7/8.
			serial := p.mode.ordered || p.mode.slots == 1
			testing.expect(t, p.service.now == (u64(12) if serial else u64(8)))
			testing.expect(t, p.service.reads == 4 && p.issued == 4)
		}
	}
}

@(test)
miss_and_barrier :: proc(t: ^testing.T) {
	words := []u32{0x10101, 256, 0x0101_0101, 0, 0, 0x10101, 127, 0xe000_0000}
	r: Group_Replay
	init_groups(&r)
	testing.expect(t, group_command(&r, words, []u32{3, 1, 0}) == len(words))
	testing.expect(t, r.isolated == 1 && r.barriers == 1)
	for &p in r.paths {
		if p.service.policy.label == "registered" {
			// First hit completes at 3. Fill starts then. Byte 127 becomes
			// visible at 44 and the command waits for its ALU to finish.
			testing.expect(t, p.service.now == 47 && p.service.fills == 1)
		}
	}
	testing.expect(t, group_command(&r, words, []u32{3, 17, 0}) == 0)
	testing.expect(t, group_command(&r, words, []u32{4, 1, 0}) == 0)
	init_groups(&r)
	testing.expect(t, group_command(&r, words[:2], []u32{1, 1, 0}) == 0)
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
