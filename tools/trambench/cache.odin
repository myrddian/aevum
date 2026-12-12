/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package trambench

// Every configuration sees the same sequence. The hint trial inserts an eager
// prefetch of each LOAD source, or only outside band loops. Both use the
// same LRU replacement as the two-way control that ignores every hint.
Hints :: enum u32 {
	Ignore,
	All,
	Outside_Bands,
}

Stats :: struct {
	probes, misses, prefetched, invalidated: u64,
}

Cache :: struct {
	shift:     u32,
	two_way:   bool,
	hints:     Hints,
	mask:      u32,
	sets:      [][2]u32,
	stats:     Stats,
}

Origin :: struct {
	address, loaded: u32,
}

Space :: struct {
	origins: []Origin,
	caches: [16]Cache,
	samples, loaded: u64,
}

Replay :: struct {
	spaces: [2]Space,
	written: []u32,
	has_load: bool,
}

init :: proc(r: ^Replay, input, maps, vram: u32) {
	r.written = make([]u32, vram)
	for &s, index in r.spaces {
		size := input if index == 0 else maps
		s.origins = make([]Origin, size)
		for &c, i in s.caches {
			c.shift = 5 + u32(i / 4)
			c.two_way = i % 4 != 0
			c.hints = Hints(max(i % 4 - 1, 0))
			n := size >> (c.shift + u32(c.two_way))
			c.sets = make([][2]u32, n)
			c.mask = n - 1
		}
	}
}

destroy :: proc(r: ^Replay) {
	for &s in r.spaces {
		for &c in s.caches {
			delete(c.sets)
		}
		delete(s.origins)
	}
	delete(r.written)
}

// Zero means invalid. In a two-way set slot 0 is the most recently used line.
access :: #force_inline proc(c: ^Cache, block: u32, hint: bool) {
	entry := &c.sets[block & c.mask]
	key := block + 1
	if !hint {
		c.stats.probes += 1
	}
	if entry[0] == key {
		return
	}
	if entry[1] != key {
		if hint {
			c.stats.prefetched += 1
		} else {
			c.stats.misses += 1
		}
	}
	if c.two_way {
		entry[1] = entry[0]
	}
	entry[0] = key
}

invalidate :: proc(c: ^Cache, first, last: u32) {
	for block in (first >> c.shift) ..= (last >> c.shift) {
		entry := &c.sets[block & c.mask]
		key := block + 1
		if entry[0] == key {
			entry[0] = entry[1]
		} else if entry[1] != key {
			continue
		}
		entry[1] = 0
		c.stats.invalidated += 1
	}
}

// One lookup per line touched within the lane's sample. A split mapping can
// come from two different LOADs, so translate each byte before combining them.
sample :: proc(r: ^Replay, space, offset, width: u32) -> bool {
	s := &r.spaces[space]
	if offset + width > u32(len(s.origins)) {
		return false
	}
	s.samples += u64(width)
	previous := max(u32)
	for i in 0 ..< width {
		origin := s.origins[offset + i]
		if origin.loaded == 0 || r.written[origin.address] > origin.loaded {
			return false
		}
		if i == 0 || origin.address >> 5 != previous >> 5 {
			for &c in s.caches {
				block := origin.address >> c.shift
				if block != previous >> c.shift {
					access(&c, block, false)
				}
			}
		}
		previous = origin.address
	}
	return true
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
