/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package monitor

import "core:fmt"
import "cons32:microcode"
import "cons32:simulator/machine"
import cpu "cons32:simulator/bindings"

// --native GUEST --mmu HANDLERS runs a guest on the protected profile one edge at a time and
// reports each privilege change in the lines of the RTL bench (fpga/test/compact/test.sh --mmu):
// ENTER and LEAVE with the clock, "MMU walks N" for the page-table reads of each user residency,
// then "HALT tos=... live=..." or "STOP fault=N" and a summary of what the run observed.

// A guest that never halts stops at this many edges unless --clocks or --max-clocks says otherwise.
PROTECTED_CLOCKS :: 100_000_000

// Page-table reads happen only in user mode, so those of a residency are the reads since the
// previous LEAVE, including any that the ENTER edge itself latched.
Protected_Run :: struct {
	user, entered, left: bool,
	left_reads:          u64,
}

protected_options_error :: proc(options: ^Options) -> string {
	if options.mmu_handlers == "" {
		return ""
	}
	if options.native_program == "" {
		return "--mmu needs a --native guest"
	}
	if options.vblanks != 0 || options.trace_micro {
		return "--mmu cannot be combined with --vblanks or --trace-micro"
	}
	if options.max_clocks == 0 && !options.explicit_clocks {
		options.max_clocks = PROTECTED_CLOCKS
	}
	return ""
}

load_protected :: proc(system: ^machine.Machine, options: Options) -> bool {
	handlers: [microcode.IMAGE_SIZE + 1]byte
	count, ok := machine.read_host_file(options.mmu_handlers, handlers[:])
	if !ok {
		return false
	}
	if !machine.configure_mmu(system) {
		fmt.eprintln("Could not select the protected profile")
		return false
	}
	if _, parsed := microcode.read_image(handlers[:count], true); !parsed {
		fmt.eprintfln("%s: invalid CONS-32 image size or header", options.mmu_handlers)
		return false
	}
	if !load_native_file(system, options.native_program, handlers[:count]) {
		return false
	}
	fmt.printfln("CONS-32 native program %s, protected with %s", options.native_program, options.mmu_handlers)
	return true
}

run_protected :: proc(system: ^machine.Machine, options: Options) -> machine.State {
	budget := options.max_clocks if options.max_clocks != 0 else options.clocks
	run: Protected_Run
	for _ in 0 ..< budget {
		event := machine.step_edge(system)
		if event == .Idle {
			break
		}
		if user := cpu.cons32_cpu_observe(system.cpu_state, .User_Mode) != 0; user != run.user {
			report_privilege(system, &run, user)
		}
		if event == .Trapped {
			break
		}
	}
	state := machine.inspect(system)
	report_protected_end(system, state, run)
	return state
}

@(private = "file")
report_privilege :: proc(system: ^machine.Machine, run: ^Protected_Run, user: bool) {
	clocks := machine.clock_count(system)
	record := machine.protection(system)
	run.user = user
	if user {
		run.entered = true
		fmt.printfln("ENTER clock=%d", clocks)
		return
	}
	run.left = true
	fmt.printfln("LEAVE clock=%d status=%02x va=%08x pc=%08x next=%08x", clocks, record.status, record.va,
		record.pc, record.next)
	fmt.printfln("MMU walks %d", record.walk_reads - run.left_reads)
	run.left_reads = record.walk_reads
}

@(private = "file")
report_protected_end :: proc(system: ^machine.Machine, state: machine.State, run: Protected_Run) {
	switch state.phase {
	case .Halted:
		fmt.printfln("HALT tos=%08x live=%d", state.native.tos, state.native.buffered)
	case .Faulted:
		fmt.printfln("STOP fault=%d", u32(state.fault))
	case .Fetch, .Read, .Execute, .Lookup, .Bus_Wait, .Interrupt_Wait:
		fmt.println("RUNNING")
	}
	record := machine.protection(system)
	fmt.printfln("MMU user=%d trap=%d walks=%d user_at_end=%d", int(run.entered), int(run.left),
		record.walk_reads, int(record.user))
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
