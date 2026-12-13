/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package machine

import "core:mem"
import cpu "cons32:simulator/bindings"

// The raw capture uses only u32 fields in ABI order. Each record describes one
// invocation, so two passes through the same list index remain distinguishable.
Gfx_Work :: struct {
	index, opcode, band, edges, vram, lines64, first, end: u32,
	slot, groups, pixels, writes, issued, fetch, alu, cycles: u32,
	word_cycles, input, map_bytes, rowtab, dst, unique, input_extra, map_extra: u32,
	tex, tile, spr, affine, reg, bypass, load, store: u32,
	base, stride, width, rows: u32,
}

#assert(size_of(Gfx_Work) == 4 * cpu.GFX_PROFILE_WORDS)

Gfx_Profile_Total :: struct {
	edges, vram, load, store, lines64: u32,
	draws, empty, groups, pixels, writes, issued, fetch, alu, cycles, idle: u32,
	word_cycles, input, map_bytes, rowtab, dst, input_extra, map_extra: u32,
	tex, tile, spr, affine, reg, bypass: u32,
}

Gfx_Profile :: struct {
	captured, kept, frame, commit, blank, cost, unique, commands: u32,
	start_edge: u64,
	config: Machine_Config,
	tram_ways: u32,
	total: Gfx_Profile_Total,
	one, two: Gfx_Schedule,
	bands: []Gfx_Band,
	events: []Gfx_Profile_Event,
}

Gfx_Band :: struct {
	using work: Gfx_Profile_Total,
	one, two: Gfx_Waits,
}

Gfx_Profile_Event :: struct {
	op: string,
	work: Gfx_Work,
	idle: u32,
	one, two: Gfx_Issue,
}

gfx_profile_start :: proc(m: ^Machine) -> bool {
	if m.config.graphics != cpu.GRAPHICS_V2 {
		return false
	}
	if m.gfx_profile == nil {
		data, err := mem.alloc(int(cpu.cons32_gfx_profile_size()), 8, m.allocator)
		if err != nil {
			return false
		}
		m.gfx_profile = data
	}
	gfx_profile_clear(m)
	return true
}

gfx_profile_clear :: proc(m: ^Machine) {
	if m.gfx_profile != nil {
		mem.zero(m.gfx_profile, int(cpu.cons32_gfx_profile_size()))
	}
}

gfx_profile_stop :: proc(m: ^Machine) {
	if m.gfx_profile != nil {
		mem.free(m.gfx_profile, m.allocator)
		m.gfx_profile = nil
	}
}

@(private = "file")
accumulate :: proc(t: ^Gfx_Profile_Total, r: Gfx_Work) {
	t.edges += r.edges
	t.vram += r.vram
	t.load += r.load
	t.store += r.store
	t.lines64 += r.lines64
	if is_draw(r) {
		t.draws += 1
		t.empty += u32(r.groups == 0)
	}
	t.groups += r.groups
	t.pixels += r.pixels
	t.writes += r.writes
	t.issued += r.issued
	t.fetch += r.fetch
	t.alu += r.alu
	t.cycles += r.cycles
	t.idle += 4 * r.edges - r.cycles
	t.word_cycles += r.word_cycles
	t.input += r.input
	t.map_bytes += r.map_bytes
	t.rowtab += r.rowtab
	t.dst += r.dst
	t.input_extra += r.input_extra
	t.map_extra += r.map_extra
	t.tex += r.tex
	t.tile += r.tile
	t.spr += r.spr
	t.affine += r.affine
	t.reg += r.reg
	t.bypass += r.bypass
}

// Read a whole frame before slicing for transport. The caller owns both result slices.
// Command charges exclude the frame base and the shared memory term. BANDS prepays
// one edge per band. Attribute one to each band in the band table only.
gfx_profile_read :: proc(m: ^Machine, back: u32) -> (p: Gfx_Profile, ok: bool) {
	h: [cpu.GFX_PROFILE_HEADER]u32
	n := cpu.cons32_gfx_profile_read(m.gfx_profile, back, &h, nil, 0)
	if n == 0 {
		return {}, false
	}
	raw := make([]Gfx_Work, n)
	defer delete(raw)
	cpu.cons32_gfx_profile_read(m.gfx_profile, back, &h, cast([^]u32)raw_data(raw), n)
	p.config = m.config
	p.tram_ways = cpu.cons32_gfx_cache_ways(&m.devices[0])
	p.captured, p.kept, p.frame, p.commit = h[0], h[1], h[2], h[3]
	p.blank, p.cost, p.unique, p.commands = h[4], h[5], h[6], h[7]
	p.start_edge = (u64(p.blank) * 16_000_000 + u64(h[8])) / 60
	bands: u32
	for r in raw {
		bands = max(bands, r.band)
	}
	p.bands = make([]Gfx_Band, bands)
	p.events = make([]Gfx_Profile_Event, n)
	for r, i in raw {
		p.events[i] = {op = gfx_opcode_name(r.opcode), work = r, idle = 4 * r.edges - r.cycles}
		accumulate(&p.total, r)
		if r.band != 0 && r.opcode != 0x22 {
			accumulate(&p.bands[r.band - 1].work, r)
		}
	}
	for &band in p.bands {
		band.edges += 1
		band.idle += 4
	}
	p.total.idle = 4 * p.cost - p.total.cycles
	p.one = replay_draws(&p, 1)
	p.two = replay_draws(&p, 2)
	return p, true
}

gfx_profile_release :: proc(p: Gfx_Profile) {
	delete(p.events)
	delete(p.bands)
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
