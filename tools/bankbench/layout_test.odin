/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package bankbench

import "core:testing"

// Standalone checks on constructed requests. No captured benchmark values.
@(test)
word_selection :: proc(t: ^testing.T) {
	words: [8]u32
	n := gather([]u32{0, 1, 2, 3}, false, 2, &words)
	testing.expect(t, n == 1 && words[0] == 0)
	n = gather([]u32{1, 3, 5, 7}, true, 1, &words)
	testing.expect(t, n == 5 && words[0] == 0 && words[4] == 4)
	n = gather([]u32{1, 5, 9, 13}, true, 1, &words)
	testing.expect(t, n == 8)
	testing.expect(t, busiest({1, 4, 0}, words[:n]) == 2)
}

@(test)
bank_selection :: proc(t: ^testing.T) {
	column := []u32{0, 128, 256, 384}
	testing.expect(t, busiest({0, 4, 0}, column) == 4)
	testing.expect(t, busiest({0, 4, 7}, column) == 1)
	// A diagonal can defeat exactly that XOR. Addresses remain distinct.
	diagonal := []u32{0, 129, 258, 387}
	testing.expect(t, busiest({0, 4, 0}, diagonal) == 1)
	testing.expect(t, busiest({0, 4, 7}, diagonal) == 4)
	testing.expect(t, busiest({2, 4, 7}, []u32{0, 32, 64, 96}) == 1)
}

@(test)
trace_records :: proc(t: ^testing.T) {
	r: Replay
	// Two lanes share the same map entry, then read two distinct bytes.
	tile := []u32{0x22212, 40, 41, 90}
	testing.expect(t, consume(&r, tile) == 4)
	testing.expect(t, r.spaces[1].unique == 1 && r.spaces[1].samples == 2)
	testing.expect(t, consume(&r, tile[:3]) == 0)
	testing.expect(t, consume(&r, []u32{0x22212, 40, 40, 90}) == 0)
	testing.expect(t, consume(&r, []u32{0x22212, 40, 41, 0xfffffff}) == 0)
	testing.expect(t, consume(&r, []u32{0x20000}) == 1)
	testing.expect(t, consume(&r, []u32{0x220000}) == 0)
	testing.expect(t, consume(&r, []u32{0x30505, 0, 1, 2, 3, 4}) == 0)
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
