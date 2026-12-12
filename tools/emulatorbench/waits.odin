/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package emulatorbench

import "core:fmt"
import cpu "cons32:simulator/bindings"
import "cons32:simulator/machine"

// Profile the same V2 window as the throughput bench, stepping the guest one edge at
// a time. The bucket describes device state before the edge, independent of guest code.
Wait_Phase :: enum {
	Validating,
	Pending_Work,
	Pending_Drain,
	Pending_Other,
	Unqueued_Drain,
	Other,
}

Wait_Counts :: struct {
	edges, busy, parked, dispatches: u64,
	yields, waits, publications, status_reads, stamp_reads: u64,
}

Wait_Profile :: struct {
	buckets: [Wait_Phase]Wait_Counts,
	yield_pc, wait_pc, publication_pc: u32,
	dispatches, idle: u64,
}

wait_phase :: proc(system: ^machine.Machine) -> Wait_Phase {
	// MMIO v14 GFX_STATUS. RUNNING at zero means the saved presentation
	// is still occupied. A following commit may be waiting for that drain.
	status, _ := machine.video_peek(system, 0x308)
	commit := (status >> 4) & 3
	if commit == 1 {
		return .Validating
	}
	if status & 3 == 1 {
		remaining, _ := machine.video_peek(system, 0x32c)
		if remaining == 0 {
			return .Pending_Drain if commit == 2 else .Unqueued_Drain
		}
		if commit == 2 {
			return .Pending_Work
		}
	}
	return .Pending_Other if commit == 2 else .Other
}

// Count completed guest reads only. Wait edges and host peeks never add a read.
observe_wait :: proc(
	p: ^Wait_Profile, c: ^Wait_Counts, state: rawptr, bus: cpu.Machine_Bus_Report,
) {
	c.edges += 1
	idle := cpu.cons32_cpu_observe(state, .Idle_Edges)
	c.busy += u64(idle == p.idle)
	p.idle = idle
	c.parked += u64(cpu.Phase(cpu.cons32_cpu_observe(state, .Phase)) == .Interrupt_Wait)
	if bus.source == 1 && bus.command == .Read && bus.reply_high & 1 != 0 {
		c.status_reads += u64(bus.address == 0xf005_c308)
		c.stamp_reads += u64(bus.address == 0xf005_c31c)
	}
	n := cpu.cons32_cpu_observe(state, .Native_Count)
	if n != p.dispatches {
		p.dispatches = n
		c.dispatches += 1
		pc := u32(cpu.cons32_cpu_observe(state, .IR_Address))
		c.yields += u64(pc == p.yield_pc)
		c.waits += u64(pc == p.wait_pc)
		c.publications += u64(pc == p.publication_pc)
	}
}

print_counts :: proc(label: string, c: Wait_Counts) {
	fmt.printfln("%-16s %9v %9v %9v %9v %8v %6v %6v %8v %8v", label, c.edges, c.busy, c.parked,
	             c.dispatches, c.yields, c.waits, c.publications, c.status_reads, c.stamp_reads)
}

report_waits :: proc(p: ^Wait_Profile) {
	total: Wait_Counts
	fmt.println("phase                edges      busy    parked  dispatch    yield  blank    pub   status    stamp")
	for c, phase in p.buckets {
		print_counts(fmt.tprintf("%v", phase), c)
		total.edges += c.edges
		total.busy += c.busy
		total.parked += c.parked
		total.dispatches += c.dispatches
		total.yields += c.yields
		total.waits += c.waits
		total.publications += c.publications
		total.status_reads += c.status_reads
		total.stamp_reads += c.stamp_reads
	}
	print_counts("Total", total)
}

profile_waits :: proc(system: ^machine.Machine) -> bool {
	view, err := machine.read_kernel_view(system)
	if err != .None {
		fmt.eprintln("Could not read kernel exports:", err)
		return false
	}
	defer machine.destroy_kernel_view(&view)
	p: Wait_Profile
	for symbol in view.symbols {
		switch symbol.name {
		case "TaskYield":
			p.yield_pc = symbol.target
		case "GraphicsWait":
			p.publication_pc = symbol.target
		case "WaitFrame":
			p.wait_pc = symbol.target
		}
	}
	if p.yield_pc == 0 || p.wait_pc == 0 || p.publication_pc == 0 {
		fmt.eprintln("The wait profile needs TaskYield, WaitFrame and GraphicsWait")
		return false
	}
	progress := begin_progress(system)
	before := machine.bus_idle(system)
	p.idle = before.idle
	p.dispatches = cpu.cons32_cpu_observe(system.cpu_state, .Native_Count)
	for _ in 0 ..< SAMPLES {
		count := machine.clocks_to_vblank(system)
		for _ in 0 ..< count {
			phase := wait_phase(system)
			bus: cpu.Machine_Bus_Report
			event := cpu.cons32_machine_step(
				system.cpu_state, &system.ram[0], &system.rom[0], system.ram_bytes, &system.devices[0], &bus,
			)
			if event == .Idle || event == .Trapped {
				fmt.eprintln("Guest stopped while profiling:", event)
				return false
			}
			observe_wait(&p, &p.buckets[phase], system.cpu_state, bus)
		}
		count_scene(&progress, system)
	}
	report_waits(&p)
	fmt.println(machine.bus_idle_text(machine.bus_idle_since(machine.bus_idle(system), before)))
	return verify_workload(system, false, progress)
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
