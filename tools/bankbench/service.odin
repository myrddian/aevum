/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package bankbench

// The split baseline reserves one port for writes. Dual uses both ports
// for reads until a 64-bit beat needs two writes in every selected bank.
SPLIT_INPUT :: Layout{0, 8, 6}
SPLIT_MAP :: Layout{1, 4, 6}
DUAL_INPUT :: Layout{0, 4, 7}
DUAL_MAP :: Layout{1, 2, 0}
WIDE_INPUT :: Layout{1, 4, 7}

Design :: enum {
	Split,
	Dual,
	Wide,
}

Policy :: struct {
	label: string,
	wait, gap, latency: u64,
	restart, jitter: bool,
}

POLICIES :: [?]Policy{
	{"blocking", 25, 0, 1, false, false},
	{"early", 25, 0, 1, true, false},
	{"fast", 10, 0, 1, true, false},
	{"slow", 60, 0, 1, true, false},
	{"gapped", 25, 2, 1, true, false},
	{"variable", 10, 2, 1, true, true},
	{"registered", 25, 0, 2, true, false},
}

Burst :: struct {
	first, end: u64,
	line: u32,
	is_map: bool,
}

Schedule :: struct {
	policy: Policy,
	design: Design,
	burst: Burst,
	now, reads, dependencies, blocked, drain, fills, read_on_write: u64,
}

Stage :: struct {
	addresses, lines: []u32,
	is_map: bool,
	depth: [Design]u64,
}

stage :: proc(addresses, lines: []u32, is_map: bool) -> Stage {
	a := SPLIT_MAP if is_map else SPLIT_INPUT
	b := DUAL_MAP if is_map else DUAL_INPUT
	words: [8]u32
	n := gather(addresses, is_map, a.shift, &words)
	depth: [Design]u64
	depth[.Split] = u64(busiest(a, words[:n]))
	depth[.Dual] = u64(busiest(b, words[:n]))
	depth[.Wide] = depth[.Split]
	if !is_map {
		n = gather(addresses, false, WIDE_INPUT.shift, &words)
		depth[.Wide] = u64(busiest(WIDE_INPUT, words[:n]))
	}
	return {addresses, lines, is_map, depth}
}

// The baseline has one outstanding 128-byte line. The first beat arrives
// after wait clocks. A return gap can separate successive four-beat runs.
drain :: proc(s: ^Schedule) {
	if s.now < s.burst.end {
		s.drain += s.burst.end - s.now
		s.now = s.burst.end
	}
}

start_fill :: proc(s: ^Schedule, line: u32, is_map: bool) {
	drain(s)
	wait := s.policy.wait
	if s.policy.jitter {
		// Pair layouts by fill ordinal rather than by elapsed time.
		wait += (s.fills * 17 + 3) % 31
		if s.fills % 32 == 31 {
			wait += 75
		}
	}
	s.fills += 1
	first := s.now + wait
	s.burst = {first, first + 16 + 3 * s.policy.gap, line, is_map}
}

writing :: proc(s: ^Schedule, is_map: bool) -> bool {
	b := s.burst
	return b.is_map == is_map && s.now >= b.first && s.now < b.end &&
	       (s.now - b.first) % (4 + s.policy.gap) < 4
}

// An access to the in-flight line needs all its requested beats, including
// the high byte of a straddling map entry. A write becomes visible next tick.
wait_for_bytes :: proc(s: ^Schedule, request: Stage) {
	b := s.burst
	if s.now >= b.end || b.is_map != request.is_map {
		return
	}
	ready := s.now
	for address in request.addresses {
		for byte_offset in address ..= address + u32(request.is_map) {
			if byte_offset >> 7 == b.line {
				beat := u64((byte_offset >> 3) & 15)
				ready = max(ready, b.first + beat + (beat / 4) * s.policy.gap + 1)
			}
		}
	}
	s.dependencies += ready - s.now
	s.now = ready
}

serve :: proc(s: ^Schedule, request: Stage) {
	for line in request.lines {
		start_fill(s, line, request.is_map)
		if !s.policy.restart {
			drain(s)
		}
	}
	wait_for_bytes(s, request)
	depth := request.depth[s.design]
	ports := u64(1) if s.design == .Split else u64(2)
	ideal := (depth + ports - 1) / ports
	s.reads += ideal
	start := s.now
	for depth > 0 {
		available := ports
		if writing(s, request.is_map) {
			available = 0 if s.design == .Dual else 1
			if available > 0 {
				s.read_on_write += 1
			}
		}
		s.now += 1
		depth -= min(depth, available)
	}
	s.blocked += s.now - start - ideal
	// Reads pipeline at one request per port per clock. Wait for the final
	// result before the next dependent stage or the ALU can consume it.
	s.now += s.policy.latency - 1
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
