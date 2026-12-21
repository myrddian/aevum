/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package disk_irq

import "core:fmt"
import "core:os"
import "core:strings"
import cpu "cons32:simulator/bindings"
import "cons32:simulator/machine"

DISK_IRQ :: 1 << 3

advance :: proc(system: ^machine.Machine, clocks: u32) {
	_, reason := machine.run_until(system, clocks)
	assert(reason == .Budget)
}

on_screen :: proc(system: ^machine.Machine, text: string) -> bool {
	for row in 0 ..< 30 {
		line := machine.text_row(system, row)
		found := strings.contains(line, text)
		delete(line)
		if found {
			return true
		}
	}
	return false
}

// Whether the adapter waits for the host's answer to a block of target 0.
held_request :: proc(system: ^machine.Machine) -> bool {
	target, lba, tag: u32
	command := cpu.cons32_adapter_request(&system.devices[0], &target, &lba, &tag, nil)
	return command == cpu.ADAPTER_READ && target == 0
}

wait_for_disk :: proc(system: ^machine.Machine) {
	for _ in 0 ..< 200 {
		advance(system, 100_000)
		io := machine.inspect_io(system)
		if held_request(system) && io.irq_enable & DISK_IRQ != 0 &&
		   machine.inspect(system).phase == .Interrupt_Wait {
			return
		}
	}
	panic("guest did not park while waiting for disk IRQ 3")
}

main :: proc() {
	system: machine.Machine
	assert(machine.init(&system))
	defer machine.destroy(&system)
	assert(machine.load_disk_file(&system, os.args[2]))
	code, err := os.read_entire_file(os.args[1], context.allocator)
	assert(err == nil && machine.load_native(&system, code))
	defer delete(code)
	advance(&system, 48_000_000)
	devices := &system.devices[0]
	// The host takes over target 0's medium and holds each block until it answers.
	assert(cpu.cons32_adapter_mount(devices, 0, 65_536, 0) == 1)
	system.adapter_hold = true
	_, ok := machine.type_text(&system, "cat /README.TXT\n")
	assert(ok)
	wait_for_disk(&system)
	before, view_error := machine.read_kernel_info(&system)
	assert(view_error == .None)
	advance(&system, 3_200_000) // Hold the medium for 200 ms while the scheduler runs.
	after, after_error := machine.read_kernel_info(&system)
	assert(after_error == .None && after.ticks > before.ticks)
	assert(held_request(&system))
	state := make([]u8, machine.snapshot_size(&system))
	defer delete(state)
	assert(machine.save_snapshot(&system, state) && machine.restore_snapshot(&system, state))

	delivered := false
	for _ in 0 ..< 400 {
		target, lba, tag: u32
		cmd := cpu.cons32_adapter_request(devices, &target, &lba, &tag, nil)
		if cmd != 0 {
			assert(cmd == cpu.ADAPTER_READ && target == 0)
			sector := &system.devices[cpu.DISK_OFFSET + int(lba) * 512]
			assert(cpu.cons32_adapter_reply(devices, target, lba, tag, 1, sector) == 1)
		}
		advance(&system, 100_000)
		if on_screen(&system, "CONS-32 system disk") {
			delivered = true
			break
		}
	}
	assert(delivered, "file contents did not reach the shell")
	assert(on_screen(&system, "target 0 media changed, remounting"))
	fmt.println("File read slept through 200 ms of media delay, restored, and resumed on disk IRQ")
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
