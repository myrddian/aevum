/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package monitor

import "core:fmt"
import "core:os"
import "cons32:simulator/hostfile"
import "cons32:simulator/machine"
import cpu "cons32:simulator/bindings"

// The host files the monitor reads and writes: native images, ROM, MMU handlers and snapshots.

// Loads a C32N image with the stack-v6 handlers, or with handlers, the bytes of a C32U image.
load_native_file :: proc(system: ^machine.Machine, path: string, handlers := machine.NATIVE_MICROCODE) -> bool {
	data, err := make([]byte, machine.NATIVE_IMAGE_CAPACITY + 1)
	if err != nil {
		fmt.eprintln("Could not allocate a native image buffer")
		return false
	}
	defer delete(data)
	count, ok := machine.read_host_file(path, data)
	if !ok {
		return false
	}
	if !machine.load_native(system, data[:count], handlers) {
		fmt.eprintfln("%s: %s", path, machine.native_load_error(system, data[:count]))
		return false
	}
	return true
}

load_rom_file :: proc(system: ^machine.Machine, path: string) -> bool {
	data: [cpu.ROM_BYTES + 1]byte
	count, ok := machine.read_host_file(path, data[:])
	if !ok {
		return false
	}
	if !machine.load_rom(system, data[:count]) {
		fmt.eprintfln("%s: ROM exceeds %d bytes", path, cpu.ROM_BYTES)
		return false
	}
	return true
}

restore_file :: proc(system: ^machine.Machine, path: string) -> bool {
	// One byte more than a protected snapshot of this machine, so a larger file is rejected by length.
	data, err := make([]byte, machine.snapshot_size(system) + machine.SNAPSHOT_MMU_BYTES + 1)
	if err != nil {
		fmt.eprintln("Could not allocate a snapshot read buffer")
		return false
	}
	defer delete(data)

	count, ok := machine.read_host_file(path, data)
	if !ok {
		return false
	}
	if !machine.restore_snapshot(system, data[:count]) {
		if message := machine.snapshot_ram_mismatch(system, data[:count]); message != "" {
			fmt.eprintfln("%s: %s", path, message)
		} else if message := machine.snapshot_config_mismatch(system, data[:count]); message != "" {
			fmt.eprintfln("%s: %s", path, message)
		} else {
			fmt.eprintfln("%s: invalid CONS-32 snapshot", path)
		}
		return false
	}
	return true
}

// The machine configuration of the snapshot at path, read from its header, for a restore that
// names no --graphics (Stage 6 ruling N3). A file without a valid configuration yields V1, so
// that restore_file reports the file itself.
restore_config :: proc(path: string) -> (machine.Machine_Config, bool) {
	header: [machine.SNAPSHOT_CONFIG_START + 20]byte
	count, ok := machine.read_host_file(path, header[:])
	if !ok {
		return {}, false
	}
	config, valid := machine.snapshot_config(header[:count])
	return config if valid else machine.EMULATOR_1_CONFIG, true
}

save_file :: proc(system: ^machine.Machine, path: string) -> bool {
	data, allocation_error := make([]byte, machine.snapshot_size(system))
	if allocation_error != nil {
		fmt.eprintln("Could not allocate a snapshot write buffer")
		return false
	}
	defer delete(data)
	if !machine.save_snapshot(system, data) {
		return false
	}

	err := hostfile.write_replace(path, data)
	if err != nil {
		fmt.eprintfln("%s: %s", path, os.error_string(err))
		return false
	}
	return true
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
