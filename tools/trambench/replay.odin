/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package trambench

// Offsets of trace records are monotonic version stamps. A later write makes
// the original explicit TRAM value unsafe to replace with a VRAM sample.
fits :: proc(base, stride, width, rows: u32, length: int) -> bool {
	if width == 0 || rows == 0 || rows > 4096 || width > 4096 || stride < width {
		return false
	}
	return u64(base) + u64(rows - 1) * u64(stride) + u64(width) <= u64(length)
}

load_rows :: proc(r: ^Replay, space, src: u32, args: []u32, stamp: u32, hint := false) -> bool {
	s := &r.spaces[space]
	dst, ss, ds, width, rows := args[0], args[1], args[2], args[3], args[4]
	if !fits(src, ss, width, rows, len(r.written)) ||
	   (!hint && !fits(dst, ds, width, rows, len(s.origins))) {
		return false
	}
	r.has_load = true
	if !hint {
		s.loaded += u64(width) * u64(rows)
	}
	for y in 0 ..< rows {
		start := src + y * ss
		if !hint {
			for x in 0 ..< width {
				s.origins[dst + y * ds + x] = {start + x, stamp}
			}
		}
		for &c in s.caches {
			if c.hints == .All || (c.hints == .Outside_Bands && args[5] == 0) {
				for block in (start >> c.shift) ..= ((start + width - 1) >> c.shift) {
					access(&c, block, true)
				}
			}
		}
	}
	return true
}

write_rows :: proc(r: ^Replay, base, stride, width, rows, stamp: u32) -> bool {
	if !fits(base, stride, width, rows, len(r.written)) {
		return false
	}
	// Before the first LOAD no stale mappings or cached data can exist.
	if !r.has_load {
		return true
	}
	for y in 0 ..< rows {
		start := base + y * stride
		for &version in r.written[start:start + width] {
			version = stamp
		}
		for &s in r.spaces {
			for &c in s.caches {
				invalidate(&c, start, start + width - 1)
			}
		}
	}
	return true
}

// The frame delimiter is consumed separately. Unknown and scratch records,
// stale sources and incomplete rectangles invalidate the entire comparison.
consume :: proc(r: ^Replay, words: []u32, stamp: u32) -> int {
	op := words[0] >> 28
	base := words[0] & 0x0fff_ffff
	switch op {
	case 0, 1, 2:
		if sample(r, u32(op == 1), base, 1 << op) {
			return 1
		}
	case 9, 10, 11:
		// Managed PP samples carry the backing address directly.
		width := u32(1) << (op - 9)
		if base + width > u32(len(r.written)) {
			return 0
		}
		r.has_load = true
		s := &r.spaces[int(op == 10)]
		s.samples += u64(width)
		for &c in s.caches {
			for block in (base >> c.shift) ..= ((base + width - 1) >> c.shift) {
				access(&c, block, false)
			}
		}
		return 1
	case 12, 13:
		if len(words) >= 7 && words[6] <= 1 && load_rows(r, op - 12, base, words[1:7], stamp, true) {
			return 7
		}
	case 4, 5:
		if len(words) >= 7 && words[6] <= 1 && load_rows(r, op - 4, base, words[1:7], stamp) {
			return 7
		}
	case 6:
		if len(words) >= 4 && write_rows(r, base, words[1], words[2], words[3], stamp) {
			return 4
		}
	case 7:
		if write_rows(r, base, 4, 4, 1, stamp) {
			return 1
		}
	}
	return 0
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
