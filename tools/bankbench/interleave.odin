/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package bankbench

// Every variant shares one launch path, one four-lane ALU, one outstanding
// fill and the split TRAM ports. Slot counts do not multiply those resources.
Context_Mode :: struct {
	name: string,
	slots: int,
	ordered: bool,
}

MODES :: [?]Context_Mode{
	{"one", 1, false},
	{"ordered3", 3, true},
	{"two", 2, false},
	{"three", 3, false},
	{"four", 4, false},
	{"eight", 8, false},
}

Group_Path :: struct {
	service: Schedule,
	mode: Context_Mode,
	free: [8]u64,
	alu, slot_wait, issued, reads, batches: u64,
	next: int,
}

// Groups in a batch all run the same program. A multiple of each tested
// width lets the host bound scratch storage without inventing timing fences.
Group_Word :: struct {
	input, maps: Stage,
}

Group :: struct {
	words: [16]Group_Word,
}

Batch :: struct {
	groups: [24]Group,
	count, length: int,
}

// A synchronous stage occupies the launch path through the last read.
// Its registered result can arrive later, while another group issues.
launch :: proc(p: ^Group_Path, after: u64, request: Stage) -> u64 {
	s := &p.service
	if after > s.now {
		p.slot_wait += after - s.now
		s.now = after
	}
	if len(request.addresses) == 0 {
		s.now += 1
		return s.now - 1
	}
	serve(s, request)
	p.reads += 1
	result := s.now
	s.now -= s.policy.latency - 1
	return result
}

// One ALU retirement per tick in issue order. No register or predicate of
// this context can be read again before the current word has completed.
retire :: proc(p: ^Group_Path, slot: int, ready: u64) {
	p.alu = max(p.alu, ready) + 1
	p.free[slot] = p.alu
	p.issued += 1
}

// Stripe one logical instruction across the resident groups. For TILE,
// launch all map accesses first and use the matching return before input.
// No other launch shares a read round, even on a different bank.
stripe :: proc(p: ^Group_Path, groups: []Group, word: int) {
	ready: [8]u64
	for &group, i in groups {
		op := &group.words[word]
		slot := (p.next + i) % p.mode.slots
		if len(op.maps.addresses) > 0 {
			ready[i] = launch(p, p.free[slot], op.maps)
		} else {
			ready[i] = launch(p, p.free[slot], op.input)
		}
	}
	for &group, i in groups {
		op := &group.words[word]
		if len(op.maps.addresses) > 0 && len(op.input.addresses) > 0 {
			ready[i] = launch(p, ready[i], op.input)
		}
		retire(p, (p.next + i) % p.mode.slots, ready[i])
	}
}

schedule_batch :: proc(p: ^Group_Path, b: ^Batch) {
	width := 1 if p.mode.ordered else p.mode.slots
	for first := 0; first < b.count; first += width {
		end := min(first + width, b.count)
		for j in 0 ..< b.length {
			stripe(p, b.groups[first:end], j)
		}
		p.next = (p.next + end - first) % p.mode.slots
		p.batches += 1
	}
}

// A fence waits for older ALU results. A group boundary alone does not
// have to wait for a fill tail. The command barrier drains that separately.
fence :: proc(p: ^Group_Path) {
	p.service.now = max(p.service.now, p.alu)
	p.next = 0
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
