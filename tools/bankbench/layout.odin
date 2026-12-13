/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package bankbench

// A hit-only model. Each word is read once and can feed any matching lane.
// Broadcast only when the whole word address matches.
Layout :: struct {
	shift, banks, skew: u32,
}

Counts :: struct {
	words: u64,
	rounds: [9]u64,
}

Trial :: struct {
	layout: Layout,
	counts: Counts,
}

Space :: struct {
	trials: [dynamic]Trial,
	samples, active, unique: u64,
}

// Shift the high bits of the byte address down to XOR them into the
// bank index. The row index is unchanged, so this is a permutation.
// All taps lie below the way bit even at minimum two-way capacity.
layouts :: proc(is_map: bool) -> [dynamic]Trial {
	trials: [dynamic]Trial
	first := 1 if is_map else 0
	for shift in u32(first) ..= 4 {
		for banks in ([5]u32{1, 2, 4, 8, 16}) {
			if banks << shift > 128 {
				continue
			}
			append(&trials, Trial{layout = {shift, banks, 0}})
			if banks > 1 {
				// At minimum size a way holds 8 KiB map or 32 KiB input.
				way_bits := u32(13) if is_map else u32(15)
				for skew in u32(5) ..= 11 {
					if banks << skew > 1 << way_bits || banks << shift > 1 << skew {
						continue
					}
					append(&trials, Trial{layout = {shift, banks, skew}})
				}
			}
		}
	}
	return trials
}

// Four lanes, each making one byte read or a possibly unaligned map pair.
// At each width enumerate distinct aligned words before selecting banks.
gather :: proc(addresses: []u32, is_map: bool, shift: u32, words: ^[8]u32) -> int {
	count := 0
	for address in addresses {
		last := (address + u32(is_map)) >> shift
		for word in (address >> shift) ..= last {
			present := false
			for i in 0 ..< count {
				if words[i] == word {
					present = true
					break
				}
			}
			if !present {
				words[count] = word
				count += 1
			}
		}
	}
	return count
}

busiest :: proc(layout: Layout, words: []u32) -> u32 {
	used: [16]u8
	peak: u8
	for word in words {
		bank := word
		if layout.skew != 0 {
			bank ~= word >> (layout.skew - layout.shift)
		}
		bank &= layout.banks - 1
		used[bank] += 1
		peak = max(peak, used[bank])
	}
	return u32(peak)
}

measure :: proc(s: ^Space, is_map: bool, addresses: []u32, samples: u32) {
	if len(addresses) == 0 {
		return
	}
	s.samples += u64(samples)
	s.active += 1
	s.unique += u64(len(addresses))
	words: [8]u32
	shift := ~u32(0)
	count := 0
	for &t in s.trials {
		if shift != t.layout.shift {
			shift = t.layout.shift
			count = gather(addresses, is_map, shift, &words)
		}
		peak := busiest(t.layout, words[:count])
		t.counts.rounds[peak] += 1
		t.counts.words += u64(count)
	}
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
