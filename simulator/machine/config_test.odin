/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package machine

import "core:mem"
import "core:testing"
import cpu "cons32:simulator/bindings"

// Machine configurations (spec/abi/c-odin-v22.md, Creating a machine): their device sizes, the bus
// contract each needs, and a V2 machine created and reset by the order of creation.

@(test)
config_sizes :: proc(t: ^testing.T) {
	testing.expect_value(t, config_device_bytes(EMULATOR_1_CONFIG), 40_295_552)
	testing.expect_value(t, config_device_bytes(EMULATOR_2_MIN_CONFIG), 53_096_576)
	testing.expect_value(t, config_bus_contract(EMULATOR_1_CONFIG), 8)
	testing.expect_value(t, config_bus_contract(EMULATOR_2_MIN_CONFIG), 9)

	bad := EMULATOR_2_MIN_CONFIG
	bad.tram_input = 196_608
	testing.expect_value(t, config_device_bytes(bad), 0)
	tracker: mem.Tracking_Allocator
	mem.tracking_allocator_init(&tracker, context.allocator)
	defer mem.tracking_allocator_destroy(&tracker)
	system: Machine
	testing.expect(t, !init(&system, mem.tracking_allocator(&tracker), config = bad))
	testing.expect_value(t, len(tracker.allocation_map), 0)
	testing.expect_value(t, len(tracker.bad_free_array), 0)
}

@(test)
compact_hardware :: proc(t: ^testing.T) {
	system: Machine
	testing.expect(t, !init(&system, ram_bytes = 64 * 1_048_576, config = V2_CONFIG))
	if !testing.expect(t, init(&system, ram_bytes = V2_RAM_BYTES, config = V2_CONFIG)) {
		return
	}
	defer destroy(&system)
	testing.expect_value(t, guest_features(t, &system), 24)
	status, ok := video_peek(&system, 0x308)
	testing.expect(t, ok)
	testing.expect_value(t, status, 0x400)
	data := make([]byte, snapshot_size(&system))
	defer delete(data)
	testing.expect(t, !save_snapshot(&system, data))
	testing.expect(t, reset(&system))
	testing.expect_value(t, guest_features(t, &system), 24)
}

// SYSTEM_FEATURES, global sequencer register 018 (peripherals v12, system copies).
@(private = "file")
SYSTEM_FEATURES :: u32(0xf005e018)
// GFX_VERSION, offset 300 of the video page (peripherals v14).
@(private = "file")
GFX_VERSION :: u32(0x300)

// Reads SYSTEM_FEATURES with a guest LOAD and returns the word the guest stored.
@(private = "file")
guest_features :: proc(t: ^testing.T, system: ^Machine) -> u32 {
	b: Builder
	lit(&b, SYSTEM_FEATURES)
	op(&b, .LOAD)
	record(&b, 1)
	op(&b, .HALT)
	state := run_native(t, system, finish(&b))
	testing.expect_value(t, state.phase, cpu.Phase.Halted)
	word, _ := peek_ram_word(system, RESULTS)
	return word
}

@(private = "file")
expect_v2_machine :: proc(t: ^testing.T, system: ^Machine) {
	testing.expect_value(t, system.config, EMULATOR_2_MIN_CONFIG)
	testing.expect_value(t, len(system.devices), 53_096_576)
	testing.expect_value(t, cpu.cons32_cpu_observe(system.cpu_state, .Bus_Contract), 8 + 1)
	version, ok := video_peek(system, GFX_VERSION)
	testing.expect(t, ok)
	testing.expect_value(t, version, 2)
	testing.expect_value(t, guest_features(t, system) & 8, 8)
}

@(test)
v2_machine_boots :: proc(t: ^testing.T) {
	system: Machine
	if !testing.expect(t, init(&system, config = EMULATOR_2_MIN_CONFIG)) {
		return
	}
	defer destroy(&system)
	expect_v2_machine(t, &system)
	testing.expect(t, reset(&system))
	expect_v2_machine(t, &system)

	v1: Machine
	if !testing.expect(t, init(&v1)) {
		return
	}
	defer destroy(&v1)
	testing.expect_value(t, v1.config, EMULATOR_1_CONFIG)
	testing.expect_value(t, cpu.cons32_cpu_observe(v1.cpu_state, .Bus_Contract), 8)
	testing.expect_value(t, guest_features(t, &v1) & 8, 0)
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
