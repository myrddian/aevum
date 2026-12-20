// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

package machine

import "core:encoding/endian"
import "core:testing"
import cpu "cons32:simulator/bindings"

@(test)
private_snapshot_full_file :: proc(t: ^testing.T) {
	system, fork: Machine
	if !testing.expect(t, init(&system)) {
		return
	}
	defer destroy(&system)
	if !testing.expect(t, init(&fork)) {
		return
	}
	defer destroy(&fork)

	b: Builder
	for index in 0..<64 {
		lit(&b, u32(index + 1000))
	}
	op(&b, .SAVE, .RESTORE, .HALT)
	state := run_native(t, &system, finish(&b))
	testing.expect_value(t, state.phase, cpu.Phase.Halted)
	testing.expect_value(t, state.native.buffered, 64)
	testing.expect_value(t, state.native.dsp, 0x00f00000)
	expect_ram(t, &system, 0x00f00000 - 65 * 4, {64, 1000, 1001})
	expect_ram(t, &system, 0x00f00000 - 4, {1063})
	image := make([]byte, snapshot_size(&system))
	defer delete(image)
	testing.expect(t, save_snapshot(&system, image))
	testing.expect_value(t, image[4], SNAPSHOT_ADAPTER_VERSION)
	ABI :: SNAPSHOT_CPU_START + 8 * 6018
	abi, _ := endian.get_u64(image[ABI:][:8], .Little)
	testing.expect_value(t, abi, 4)
	refuse_word(t, &fork, image, ABI, 3, "unknown private CPU ABI")
	// A v19 or v20 header names a file without the adapter part.
	image[4] = 19
	expect_refused(t, &fork, image, "legacy header on private snapshot")
	image[4] = 20
	expect_refused(t, &fork, image, "v20 header on a v21 file")
	image[4] = SNAPSHOT_ADAPTER_VERSION
	testing.expect(t, restore_snapshot(&fork, image))
	testing.expect_value(t, fork.version, 7)
	got := read_data_stack(&fork, 64)
	defer delete(got)
	if testing.expect_value(t, len(got), 64) {
		for value, i in got {
			testing.expect_value(t, value, 1063 - u32(i))
		}
	}
}

@(test)
private_restore_one_result :: proc(t: ^testing.T) {
	system: Machine
	if !testing.expect(t, init(&system)) {
		return
	}
	defer destroy(&system)
	b: Builder
	for i in 0..<63 {
		lit(&b, u32(i))
	}
	op(&b, .SAVE)
	lit(&b, 1234)
	op(&b, .RESTORE, .HALT)
	state := run_native(t, &system, finish(&b))
	testing.expect_value(t, state.phase, cpu.Phase.Halted)
	testing.expect_value(t, state.native.tos, 1234)
	testing.expect_value(t, state.native.nos, 62)
	testing.expect_value(t, state.native.buffered, 64)
	testing.expect_value(t, state.native.dsp, 0x00f00000)
}

@(test)
private_restore_overflow :: proc(t: ^testing.T) {
	b: Builder
	for i in 0..<64 {
		lit(&b, u32(i))
	}
	op(&b, .SAVE)
	lit(&b, 1234)
	op(&b, .RESTORE)
	state := expect_native_fault(t, &b, .Micro_Trap, 2)
	testing.expect_value(t, state.native.tos, 1234)
	testing.expect_value(t, state.native.buffered, 1)
	testing.expect_value(t, state.native.dsp, 0x00f00000 - 65 * 4)
}
