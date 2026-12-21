/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package machine

import "core:fmt"
import cpu "cons32:simulator/bindings"

// The machine configuration of C/Odin ABI v22 (spec/abi/c-odin-v22.md, Creating a machine): the
// graphics selection and the four sizes of the V2 device. A machine is given one at init and
// keeps it for life. Snapshot v20 covers the two historical emulators.

Machine_Config :: struct {
	// Host selector. V2 and emulator_2 both expose guest graphics version 2.
	graphics:    u32,
	// Bytes of input TRAM, map RAM, each output band buffer and VRAM. All zero for V1.
	tram_input:  u32,
	tram_map:    u32,
	tram_output: u32,
	vram:        u32,
}

// The legacy device and differential reference.
EMULATOR_1_CONFIG :: Machine_Config{graphics = cpu.GRAPHICS_V1}

// The hardware profile fixes both the memory geometry and the device set.
V2_RAM_BYTES :: u32(32 * 1_048_576)
V2_CONFIG :: Machine_Config{cpu.GRAPHICS_COMPACT, 65_536, 16_384, 32_768, 16_777_216}

// The second historical emulator with its minimum sizes.
EMULATOR_2_MIN_CONFIG :: Machine_Config {
	graphics    = cpu.GRAPHICS_V2,
	tram_input  = 65_536,
	tram_map    = 16_384,
	tram_output = 32_768,
	vram        = 16_777_216,
}

// The size of the device array for a configuration, or 0 when the configuration is not valid.
// Every device array length comes from here, never from cpu.DEVICE_BYTES (ABI v22 ruling A7).
config_device_bytes :: proc(config: Machine_Config) -> int {
	return int(
		cpu.cons32_devices_bytes(
			config.graphics,
			config.tram_input,
			config.tram_map,
			config.tram_output,
			config.vram,
		),
	)
}

// The CPU bus contract a configuration needs: 9 with Graphics V2 and 8 otherwise.
config_bus_contract :: proc(config: Machine_Config) -> u32 {
	return 9 if config.graphics != cpu.GRAPHICS_V1 else 8
}

// Profile names are independent of the guest device version and snapshot IDs.
profile_name :: proc(config: Machine_Config) -> string {
	switch config.graphics {
	case cpu.GRAPHICS_V1:
		return "emulator_1"
	case cpu.GRAPHICS_V2:
		return "emulator_2"
	case cpu.GRAPHICS_COMPACT:
		return "v2"
	}
	return "unknown"
}

// Describe the machine for snapshot diagnostics.
config_name :: proc(config: Machine_Config) -> string {
	if config == V2_CONFIG {
		return "MiSTer V2 build 51"
	}
	if config.graphics == cpu.GRAPHICS_V1 {
		return profile_name(config)
	}
	return fmt.tprintf(
		"emulator_2 with %d bytes of input TRAM, %d of map RAM, %d per band buffer and %d of VRAM",
		config.tram_input,
		config.tram_map,
		config.tram_output,
		config.vram,
	)
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
