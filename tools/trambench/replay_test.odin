/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package trambench

import "core:testing"

// Standalone offline checks. No simulator run or performance threshold.
@(test)
sets_and_hints :: proc(t: ^testing.T) {
	r: Replay
	init(&r, 512, 512, 4096)
	defer destroy(&r)
	// Two source lines at the same direct index. A third line goes unused.
	load := []u32{0x40000000, 0, 512, 1, 1, 3, 1}
	testing.expect(t, consume(&r, load, 1) == 7)
	for offset in ([]u32{0, 1, 0}) {
		testing.expect(t, sample(&r, 0, offset, 1))
	}
	c := r.spaces[0].caches
	testing.expect(t, c[0].stats.misses == 3)
	testing.expect(t, c[1].stats.misses == 2)
	testing.expect(t, c[1].stats.prefetched == 0)
	testing.expect(t, c[2].stats.prefetched == 3)
	testing.expect(t, c[2].stats.misses == 2)
	testing.expect(t, c[3].stats == c[1].stats)
}

@(test)
provenance_and_invalidation :: proc(t: ^testing.T) {
	r: Replay
	init(&r, 512, 512, 4096)
	defer destroy(&r)
	testing.expect(t, !sample(&r, 0, 0, 1))
	for op in ([]u32{0x4000001f, 0x5000001f}) {
		testing.expect(t, consume(&r, []u32{op, 0, 4, 4, 4, 1, 0}, 1) == 7)
	}
	// A row-table word and a separate map entry each cross a 32-byte line.
	testing.expect(t, sample(&r, 0, 0, 4))
	testing.expect(t, sample(&r, 1, 0, 2))
	for &space in r.spaces {
		testing.expect(t, space.caches[0].stats.misses == 2)
		testing.expect(t, space.caches[4].stats.misses == 1)
		testing.expect(t, space.caches[3].stats.prefetched == 2)
	}
	testing.expect(t, consume(&r, []u32{0x70000020}, 2) == 1)
	testing.expect(t, !sample(&r, 0, 1, 1))
	testing.expect(t, consume(&r, []u32{0x40000020, 1, 1, 1, 1, 1, 0}, 3) == 7)
	testing.expect(t, sample(&r, 0, 1, 1))
	testing.expect(t, r.spaces[0].caches[0].stats.misses == 3)
	testing.expect(t, consume(&r, []u32{0x40000001, 1, 1, 1, 1, 1, 0}, 4) == 7)
	testing.expect(t, sample(&r, 0, 1, 1))
	testing.expect(t, r.spaces[0].caches[0].stats.misses == 3)
	testing.expect(t, consume(&r, []u32{0x60000001, 4, 1, 1}, 5) == 4)
	testing.expect(t, !sample(&r, 0, 1, 1))
	testing.expect(t, consume(&r, []u32{0x40000001, 1}, 6) == 0)
	testing.expect(t, consume(&r, []u32{0x80000000}, 7) == 0)
	testing.expect(t, consume(&r, []u32{0x60000fff, 2, 2, 1}, 8) == 0)
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
