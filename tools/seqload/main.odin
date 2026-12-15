/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

package seqload

import "core:fmt"
import "core:mem"
import "core:os"
import cpu "cons32:simulator/bindings"
import "cons32:simulator/machine"

published :: proc(system: ^machine.Machine) -> u32 {
	value, _ := machine.video_peek(system, machine.VIDEO_GFX_PUBLISHED_OFFSET)
	return value
}

measure :: proc(base: ^machine.Machine, label: string, mode, gap, lead: u32, guard: u32 = 0) -> bool {
	s: machine.Machine
	if !machine.init(&s, config = base.config) {
		return false
	}
	defer machine.destroy(&s)
	mem.copy(s.cpu_state, base.cpu_state, int(cpu.cons32_cpu_size()))
	copy(s.ram, base.ram)
	copy(s.rom, base.rom)
	copy(s.devices, base.devices)
	r: Result
	ok := cons32_seqload_run(
		s.cpu_state, &s.ram[0], &s.rom[0], s.ram_bytes, &s.devices[0], mode, gap, lead, guard, &r,
	)
	if ok == 0 {
		fmt.eprintfln("%s failed at mode %d", label, mode)
		return false
	}
	fmt.printfln(
		"%s mode=%d gap=%d lead=%d native=%d issues=%d frames=%d " +
		"jobs=%d missed=%d prep_p99=%d max=%d writes=%d latest=R+%d " +
		"reads=%d priority=%d displaced=%d held=%d timed=%d " +
		"refresh_deferrals=%d max_age=%d active=%d guard=%d corrected=%d",
		label, mode, gap, lead, r.native, r.issues, published(&s) - published(base), r.jobs, r.missed,
		r.p99, r.worst, r.writes, r.latest, r.reads, r.priority, r.displaced, r.held, r.timed,
		r.late_refresh, r.max_age, r.active, guard, r.corrected,
	)
	return true
}

workload :: proc(image: []byte, disk, label: string, blanks: u32, config: machine.Machine_Config) -> bool {
	base: machine.Machine
	if !machine.init(&base, config = config) {
		return false
	}
	defer machine.destroy(&base)
	if !machine.load_disk_file(&base, disk) || !machine.load_native(&base, image) {
		return false
	}
	warm, ok := machine.run_vblanks(&base, blanks)
	if !ok || warm.state.phase == .Halted || warm.state.fault != .None || published(&base) == 0 {
		fmt.eprintfln("%s did not warm up", label)
		return false
	}
	if !measure(&base, label, 0, 1, 0) {
		return false
	}
	for lead in ([3]u32{148, 340, 1400}) {
		gap := u32(4) if lead == 1400 else u32(1)
		if !measure(&base, label, 1, gap, lead) || !measure(&base, label, 16, gap, lead) {
			return false
		}
	}
	for guard in u32(1) ..= 3 {
		if !measure(&base, label, 0, 1, 0, guard) || !measure(&base, label, 16, 1, 148, guard) {
			return false
		}
	}
	return true
}

main :: proc() {
	if len(os.args) != 5 {
		fmt.eprintln("Usage: cons32-seqload KERNEL SOCCER AFFINE TUNNEL")
		os.exit(2)
	}
	image, err := os.read_entire_file(os.args[1], context.allocator)
	if err != nil {
		os.exit(1)
	}
	defer delete(image)
	fmt.println("8M edges per run. Mode 0 baseline, 1 scavenge, 16 fallback.")
	fmt.println("Guard 0 stock, 1 deadline, 2 space all cancelled RAM reads, 3 space repeated ones.")
	if !workload(image, os.args[2], "soccer", 480, machine.ORACLE_CONFIG) ||
	   !workload(image, os.args[3], "affine", 180, machine.ORACLE_CONFIG) ||
	   !workload(image, os.args[4], "tunnel", 180, machine.EMULATOR_2_MIN_CONFIG) {
		os.exit(1)
	}
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
