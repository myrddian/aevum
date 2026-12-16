/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package machine

import "core:bytes"
import "core:testing"
import cpu "cons32:simulator/bindings"

@(private)
BLOCK_BUFFER :: 0x7000

// Check the private operands when the handler first claims its trap frame.
// Delivery discards them before admitting a handler instruction.
@(private)
trap_operands :: proc(t: ^testing.T, system: ^Machine, words: []u32, loc := #caller_location) {
	for _ in 0..<100_000 {
		clock_edge(system, nil)
		if system.ram[FRAME] != 1 {
			continue
		}
		testing.expect_value(t, observe(system.cpu_state, .Buffered), u32(len(words)), loc)
		for expected, index in words {
			value: u32
			testing.expect(t, cpu.cons32_cpu_stack_buffer(system.cpu_state, u32(index), &value), loc = loc)
			testing.expect_value(t, value, expected, loc)
		}
		return
	}
	testing.expectf(t, false, "trap frame not claimed", loc = loc)
}

@(private)
block_trap :: proc(t: ^testing.T, system: ^Machine, b: ^Builder, words: []u32, loc := #caller_location) -> State {
	image := finish(b)
	defer delete(image)
	if !testing.expect(t, load_native(system, image), loc = loc) {
		return {}
	}
	trap_operands(t, system, words, loc)
	result, _ := run_until(system, 1_000_000)
	return result.state
}

@(test)
block_private_registers_have_no_ram_alias :: proc(t: ^testing.T) {
	system: Machine
	if !testing.expect(t, init(&system)) {
		return
	}
	defer destroy(&system)
	b := Builder{}
	lit(&b, 0x11)
	emit_block(&b, 0x00effff4, 0x99, 2, 0x40)
	op(&b, .DROP)
	emit_block(&b, BLOCK_BUFFER, 0x00effff8, 1, 0x3e)
	op(&b, .DROP, .HALT)
	state := run_native(t, &system, finish(&b))
	testing.expect_value(t, state.phase, cpu.Phase.Halted)
	testing.expect_value(t, state.native.tos, 0x11)
	testing.expect_value(t, state.native.dsp, 0x00f00000)
	expect_ram(t, &system, 0x00effff4, {0x99, 0x99})
	expect_ram(t, &system, BLOCK_BUFFER, {0x99})
}

// Emit literal opcode words to keep the guest cases independent of the assembler's enum.
@(private)
emit_block :: proc(b: ^Builder, dst, source, count, opcode: u32) {
	lit(b, dst)
	lit(b, source)
	lit(b, count)
	op(b, Opcode_Name(opcode))
}

@(test)
v5_1_moves_preserve_overlap_and_neighbours :: proc(t: ^testing.T) {
	Move :: struct {
		dst, source, bytes, count, opcode: u32,
	}
	cases := [?]Move{
		{12, 4, 260, 65, 0x3e},
		{4, 12, 260, 65, 0x3e},
		{5, 2, 73, 73, 0x3f},
		{2, 5, 73, 73, 0x3f},
		{100, 2, 61, 0x8000003d, 0x3f},
		{2, 2, 73, 73, 0x3f},
	}
	for moving in cases {
		system: Machine
		if !testing.expect(t, init(&system)) {
			return
		}
		defer destroy(&system)
		b := Builder{}
		emit_block(&b, BLOCK_BUFFER + moving.dst, BLOCK_BUFFER + moving.source, moving.count, moving.opcode)
		op(&b, .HALT)
		image := finish(&b)
		defer delete(image)
		if !testing.expect(t, load_native(&system, image)) {
			return
		}

		initial: [288]u8
		for &value, index in initial {
			value = u8(19 * index + 3)
		}
		expected := initial
		w := moving.bytes
		copy(expected[moving.dst:moving.dst + w], initial[moving.source:moving.source + w])
		mem := system.ram[BLOCK_BUFFER:BLOCK_BUFFER + len(initial)]
		copy(mem, initial[:])

		result, reason := run_until(&system, 16_000)
		testing.expect_value(t, reason, Stop_Reason.Halted)
		testing.expect_value(t, result.state.native.tos, u32(0))
		testing.expect(t, bytes.equal(mem, expected[:]))
	}
}

@(test)
v5_1_fill_and_fixed_port :: proc(t: ^testing.T) {
	system: Machine
	if !testing.expect(t, init(&system)) {
		return
	}
	defer destroy(&system)
	b := Builder{}
	emit_block(&b, BLOCK_BUFFER, 0x11223344, 35, 0x40)
	record(&b, 1, 0)
	emit_block(&b, BLOCK_BUFFER + 1, 0x12a5, 65, 0x41)
	record(&b, 1, 1)
	poke(&b, 0, 0xF005B000)
	for index in 0..<u32(35) {
		poke(&b, 0x80001000 + index, 0x9000 + 4 * index)
	}
	emit_block(&b, 0xF005B004, 0x9000, 35, 0x42)
	record(&b, 1, 2)
	lit(&b, 0xF005B000)
	op(&b, .LOAD)
	record(&b, 1, 3)
	poke(&b, 0, 0xF005B000)
	for index in 0..<35 {
		lit(&b, 0xF005B004)
		op(&b, .LOAD)
		record(&b, 1, 4 + index)
	}
	op(&b, .HALT)
	state := run_native(t, &system, finish(&b))
	testing.expect_value(t, state.phase, cpu.Phase.Halted)
	expect_ram(t, &system, RESULTS, {0, 0, 0, 140})
	for index in 0..<u32(35) {
		expect_ram(t, &system, RESULTS + 16 + 4 * index, {0x80001000 + index})
	}
	for index in 0..<140 {
		if index >= 1 && index < 66 {
			testing.expect_value(t, system.ram[BLOCK_BUFFER + index], u8(0xa5))
		} else {
			testing.expect_value(t, system.ram[BLOCK_BUFFER + index], u8(u32(0x11223344) >> u32(8 * (index % 4))))
		}
	}
	testing.expect_value(t, system.ram[BLOCK_BUFFER + 140], u8(0))
}

@(test)
block_zero_ignores_addresses :: proc(t: ^testing.T) {
	system: Machine
	if !testing.expect(t, init(&system)) {
		return
	}
	defer destroy(&system)
	b := Builder{}
	lit(&b, 0xdeadbeef)
	for opcode in 0x3e..<u32(0x43) {
		emit_block(&b, 0xffffffff, 0xffffffff, 0, opcode)
		record(&b, 1, int(opcode - 0x3e))
	}
	op(&b, .HALT)
	state := run_native(t, &system, finish(&b))
	testing.expect_value(t, state.phase, cpu.Phase.Halted)
	expect_ram(t, &system, RESULTS, {0, 0, 0, 0, 0})
	testing.expect_value(t, state.native.tos, u32(0xdeadbeef))

}

@(test)
v5_1_block_validation_is_before_transfer :: proc(t: ^testing.T) {
	Case :: struct {
		dst, source, count, opcode, reason, fault_address: u32,
	}
	cases := [?]Case{
		{0xfffffff0, 0x99, 32, 0x41, 15, 0},
		{BLOCK_BUFFER, 0x99, 0x40000001, 0x40, 15, 0},
		{BLOCK_BUFFER, 0x99, 0x80000001, 0x40, 15, 0},
		{BLOCK_BUFFER, BLOCK_BUFFER, 0x80000001, 0x3e, 15, 0},
		{BLOCK_BUFFER, BLOCK_BUFFER, 0x80000000, 0x3f, 15, 0},
		{BLOCK_BUFFER + 1, 0x99, 1, 0x40, 12, BLOCK_BUFFER + 1},
		{BLOCK_BUFFER, BLOCK_BUFFER + 5, 1, 0x3e, 12, BLOCK_BUFFER + 5},
		{0xF005B004, 0x00fffffc, 2, 0x42, 15, 0},
		{BLOCK_BUFFER, BLOCK_BUFFER + 8, 1, 0x42, 15, 0},
	}
	for entry in cases {
		system: Machine
		if !testing.expect(t, init(&system)) {
			return
		}
		defer destroy(&system)
		b := Builder{}
		install(&b)
		poke(&b, 0xabcdef01, BLOCK_BUFFER)
		lit(&b, entry.dst)
		lit(&b, entry.source)
		lit(&b, entry.count)
		trap_pc := builder_pc(&b)
		op(&b, Opcode_Name(entry.opcode))
		op(&b, .HALT)
		halting_handler(&b)
		state := block_trap(t, &system, &b, {entry.count, entry.source, entry.dst})
		expected := initial_frame(entry.reason, trap_pc)

		expected.fault_address = entry.fault_address
		expect_delivered(t, &system, state, expected)
		expect_ram(t, &system, BLOCK_BUFFER, {0xabcdef01})
	}
}

@(test)
v5_1_block_underflow_and_opcode_alias :: proc(t: ^testing.T) {
	system: Machine
	if !testing.expect(t, init(&system)) {
		return
	}
	defer destroy(&system)
	b := Builder{}
	install(&b)
	lit(&b, 100)
	lit(&b, 101)
	trap_pc := builder_pc(&b)
	op(&b, Opcode_Name(0x3e))
	halting_handler(&b)
	state := block_trap(t, &system, &b, {101, 100})
	expected := initial_frame(1, trap_pc)

	expect_delivered(t, &system, state, expected)

	b = Builder{}
	install(&b)
	branch(&b, .LIT, "block")
	lit(&b, 0)
	lit(&b, 1)
	mark(&b, "block")
	trap_pc = b.labels["block"]
	op(&b, Opcode_Name(0x40))
	halting_handler(&b)
	state = run_native(t, &system, finish(&b))
	expected = initial_frame(15, trap_pc)

	expect_delivered(t, &system, state, expected)
	testing.expect_value(t, system.ram[trap_pc], 0x40)
	testing.expect_value(t, system.ram[trap_pc + 1], 0)
}

// A bus error inside a chunk keeps the chunk-start operands. The fault address names the access
// and the stores before it stand (ADR 0029).
@(test)
v5_1_block_bus_error_keeps_chunk_operands :: proc(t: ^testing.T) {
	system: Machine
	if !testing.expect(t, init(&system)) {
		return
	}
	defer destroy(&system)
	b := Builder{}
	install(&b)
	poke(&b, 0x44332211, 0x00fffffc)
	poke(&b, 0xdeadbeef, BLOCK_BUFFER)
	lit(&b, BLOCK_BUFFER)
	lit(&b, 0x00fffffe)
	lit(&b, 4)
	trap_pc := builder_pc(&b)
	op(&b, Opcode_Name(0x3f))
	op(&b, .HALT)
	halting_handler(&b)
	state := block_trap(t, &system, &b, {4, 0x00fffffe, BLOCK_BUFFER})
	expected := initial_frame(12, trap_pc)

	expected.fault_address = 0x01000000
	expect_delivered(t, &system, state, expected)
	expect_ram(t, &system, BLOCK_BUFFER, {0xdead4433})
}

@(private = "file")
Beside_Case :: struct {
	opcode, offset, count: u32,
	traps:                 bool,
}

// pad NOPs move the opcode to the other half of its word. A FILLW destination is offset from
// the opcode's word.
@(private = "file")
expect_beside_opcode :: proc(t: ^testing.T, entry: Beside_Case, pad: int) {
	system: Machine
	if !testing.expect(t, init(&system)) {
		return
	}
	defer destroy(&system)
	b := Builder{}
	install(&b)
	for _ in 0..<pad {
		op(&b, Opcode_Name(0x43))
	}
	block_pc := builder_pc(&b) + 18 // after three long LITs
	dst := block_pc + entry.offset
	if entry.opcode == 0x40 {
		dst = (block_pc &~ 3) + entry.offset
	}
	emit_block(&b, dst, 0, entry.count, entry.opcode)
	op(&b, .HALT)
	halting_handler(&b)
	state := run_native(t, &system, finish(&b))
	if entry.traps {
		expected := initial_frame(15, block_pc)

		expect_delivered(t, &system, state, expected)
	} else {
		testing.expect_value(t, state.phase, cpu.Phase.Halted)
		testing.expect_value(t, state.native.tos, u32(0))
	}
}

// The opcode's two bytes [P, P + 1] are protected exactly: a range that ends just before P, or
// starts at P + 2, runs, and one that covers either byte is trap 15.
@(test)
block_destination_beside_the_opcode :: proc(t: ^testing.T) {
	cases := [?]Beside_Case{
		{0x3f, 1, 1, true},
		{0x41, 1, 1, true},
		{0x3f, neg(-3), 3, false},
		{0x3f, neg(-3), 4, true},
		{0x41, 2, 1, false},
		{0x40, 0, 1, true},
		{0x40, neg(-4), 1, false},
	}
	for entry in cases {
		for pad in 0..<2 {
			expect_beside_opcode(t, entry, pad)
		}
	}
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
