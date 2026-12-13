/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package bankbench

import "core:fmt"
import "core:mem"
import "core:os"

Group_Replay :: struct {
	paths: [3 * len(MODES)]Group_Path,
	batch: Batch,
	barriers, groups, isolated: u64,
}

init_groups :: proc(r: ^Group_Replay) {
	modes := MODES
	policies := POLICIES
	r.barriers, r.groups, r.isolated = 0, 0, 0
	index := 0
	for policy in policies {
		if policy.label == "early" || policy.label == "registered" || policy.label == "variable" {
			for mode in modes {
				r.paths[index] = {mode = mode, service = {policy = policy, design = .Split}}
				index += 1
			}
		}
	}
}

flush_groups :: proc(r: ^Group_Replay, stop: bool) {
	for &p in r.paths {
		schedule_batch(&p, &r.batch)
		if stop {
			fence(&p)
		}
	}
	r.batch.count = 0
}

setup_fill :: proc(r: ^Group_Replay, h: u32) {
	flush_groups(r, true)
	for &p in r.paths {
		start_fill(&p.service, h & 0x1f_ffff, h & 0x20_0000 != 0)
		drain(&p.service)
	}
}

// Cache events were collected in functional lane order. Isolate the entire
// group at a miss so later groups cannot consume an unissued fill. Treat
// ROWTAB draws conservatively since RFL1 has no row boundary on a table hit.
collect :: proc(r: ^Group_Replay, words: []u32, serial: bool) -> int {
	b := &r.batch
	pos := 0
	isolate := serial
	for j in 0 ..< b.length {
		d: Decoded
		n := decode_instruction(words[pos:], &d)
		if n == 0 {
			return 0
		}
		b.groups[b.count].words[j] = {
			input = stage(d.input, d.ilines, false),
			maps = stage(d.maps, d.mlines, true),
		}
		isolate = isolate || len(d.ilines) != 0 || len(d.mlines) != 0
		pos += n
	}
	r.groups += 1
	if isolate {
		last := b.count
		flush_groups(r, true)
		if last > 0 {
			b.groups[0] = b.groups[last]
		}
		r.isolated += 1
	}
	b.count += 1
	if isolate || b.count == len(b.groups) {
		flush_groups(r, isolate)
	}
	return pos
}

// A command descriptor supplies group count, program length and the row
// table flag. Empty draws and LOADs still have an RFL1 barrier.
group_command :: proc(r: ^Group_Replay, words, descriptor: []u32) -> int {
	count, length, rowtab := descriptor[0], descriptor[1], descriptor[2]
	if length > 16 || (count == 0) != (length == 0) || rowtab > 1 {
		return 0
	}
	r.batch.length = int(length)
	pos := 0
	for pos < len(words) {
		h := words[pos]
		if h == 0xe000_0000 {
			if count != 0 {
				return 0
			}
			flush_groups(r, true)
			for &p in r.paths {
				drain(&p.service)
			}
			r.barriers += 1
			return pos + 1
		}
		if h & 0xffc0_0000 == 0xf000_0000 {
			setup_fill(r, h)
			pos += 1
			continue
		}
		if count == 0 {
			return 0
		}
		n := collect(r, words[pos:], rowtab != 0)
		if n == 0 {
			return 0
		}
		pos += n
		count -= 1
	}
	return 0
}

group_report :: proc(r: ^Group_Replay, frame: u32) {
	for &p in r.paths {
		s := &p.service
		fmt.printfln("%d,%s,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
		             frame, s.policy.label, p.mode.name, r.groups, r.isolated, r.barriers, p.issued,
		             p.reads, s.reads, s.fills, p.batches, p.slot_wait, s.dependencies, s.drain,
		             s.read_on_write, s.now)
	}
}

run_groups :: proc(words, plan: []u32) -> bool {
	if len(words) < 4 || words[0] != 0x5246_4c01 || int(words[1]) != len(words) ||
	   len(plan) < 3 || plan[0] != 0x4752_5001 {
		return false
	}
	fmt.println("frame,policy,mode,groups,isolated,barriers,issued,stages,reads,fills," +
	            "batches,launch_wait,dependency,drain,overlap,clocks")
	r: Group_Replay
	i, j := 2, 1
	for j + 2 <= len(plan) {
		if i + 2 > len(words) || words[i] != 0xffff_ffff || words[i + 1] != plan[j] {
			return false
		}
		init_groups(&r)
		frame, count := plan[j], plan[j + 1]
		i += 2
		j += 2
		for command in 0 ..< count {
			if j + 3 > len(plan) {
				return false
			}
			n := group_command(&r, words[i:], plan[j:j + 3])
			if n == 0 {
				fmt.eprintfln("Frame %d command %d mismatches trace at word %d", frame, command, i)
				return false
			}
			i += n
			j += 3
		}
		group_report(&r, frame)
	}
	return i == len(words) && j == len(plan)
}

group_files :: proc(trace_path, plan_path: string) -> bool {
	trace, err := os.read_entire_file(trace_path, context.allocator)
	if err != nil {
		fmt.eprintln(trace_path, os.error_string(err))
		return false
	}
	defer delete(trace)
	plan, plan_err := os.read_entire_file(plan_path, context.allocator)
	if plan_err != nil {
		fmt.eprintln(plan_path, os.error_string(plan_err))
		return false
	}
	defer delete(plan)
	if len(trace) % 4 != 0 || len(plan) % 4 != 0 {
		return false
	}
	return run_groups(mem.slice_ptr(cast(^u32)raw_data(trace), len(trace) / 4),
	                  mem.slice_ptr(cast(^u32)raw_data(plan), len(plan) / 4))
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
