/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package machine

import "core:fmt"
import "core:mem"
import "cons32:microcode"
import "cons32:native"
import cpu "cons32:simulator/bindings"

NATIVE_MICROCODE :: #load("../../build/native-stack-v6.c32u", []byte)

MMU_MICROCODE :: #load("../../build/native-stack-v6-mmu.c32u", []byte)
USER_KERNEL :: "CONS32:MMU:USER1"

// The boot image carries a constant in its payload tail. This selects the
// handlers even when a host renames the image. It grants no user privileges.
load_native :: proc(machine: ^Machine, image: []byte, handlers: []byte = NATIVE_MICROCODE) -> bool {
	code, version := native.unpack(image)
	if version != native.VERSION_V7 || native.validate_v6(code, code_limit(machine)) != .Valid {
		return false
	}

	selected := handlers
	if len(code) >= len(USER_KERNEL) && string(code[len(code) - len(USER_KERNEL):]) == USER_KERNEL &&
	   !protected(machine) {
		if !configure_mmu(machine) {
			return false
		}
		selected = MMU_MICROCODE
	}
	program, parsed := microcode.read_image(selected, protected(machine))
	if !parsed || !load_program(machine, &program) {
		return false
	}

	mem.zero_slice(machine.ram)
	copy(machine.ram, code)
	return true
}

// Native code loads at zero and ends at or below T - 2 MiB.
@(private = "file")
code_limit :: proc(machine: ^Machine) -> int {
	return int(machine.ram_bytes) - native.V4_STACK_BYTES
}

// A host reads one additional byte to distinguish an oversized file from the largest image.
NATIVE_IMAGE_CAPACITY :: native.HEADER_BYTES + cpu.RAM_MAX_BYTES - native.V4_STACK_BYTES

// Report an image which would fit with more RAM (or with a shorter payload).
native_load_error :: proc(machine: ^Machine, image: []byte) -> string {
	code, version := native.unpack(image)
	if version != native.VERSION_V7 || len(code) <= code_limit(machine) {
		return "invalid CONS-32 native image"
	}
	more := "more than " if len(image) > NATIVE_IMAGE_CAPACITY else ""
	return fmt.tprintf(
		"the C32N v7 image holds %s%d bytes but %d MiB of RAM leaves %d bytes below the stacks",
		more,
		min(len(code), NATIVE_IMAGE_CAPACITY - native.HEADER_BYTES),
		machine.ram_bytes / (1 << 20),
		code_limit(machine),
	)
}

peek_ram_word :: proc(machine: ^Machine, address: u32) -> (u32, bool) {
	if address % 4 != 0 || address > u32(len(machine.ram) - 4) {
		return 0, false
	}
	return native.word_at(machine.ram, int(address)), true
}

// Only live private operands are visible. DSP points to software-managed frames.
native_tos :: proc(machine: ^Machine) -> (u32, bool) {
	state := machine.cpu_state
	if observe(state, .Buffered) >= 1 {
		return observe(state, .TOS), true
	}
	return 0, false
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
