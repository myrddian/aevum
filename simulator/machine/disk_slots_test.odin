/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package machine

import "core:os"
import "core:strings"
import "core:testing"
import cpu "cons32:simulator/bindings"

// The host media of the adapter's slots (disk_slots.odin, spec/devices/mmio-v15.md).

@(private = "file")
ADAPTER :: 0xF0054210

@(private = "file")
adapter_word :: proc(system: ^Machine, offset: u32) -> u32 {
	return u32(cpu.cons32_devices_bus(&system.devices[0], .Read, ADAPTER + offset, 0, 15))
}

// The first word of the 512-byte buffer at F0054000.
@(private = "file")
buffer_word :: proc(system: ^Machine) -> u32 {
	return u32(cpu.cons32_devices_bus(&system.devices[0], .Read, 0xF0054000, 0, 15))
}

// Issues a command of one CDB word plus LBA and length words to target and ticks to its end.
@(private = "file")
command :: proc(t: ^testing.T, system: ^Machine, target: u32, cdb: [3]u32) -> u32 {
	devices := &system.devices[0]
	words := [5]u32{target, cdb[0], cdb[1], cdb[2], 1}
	for value, index in words {
		reply := cpu.cons32_devices_bus(devices, .Write, ADAPTER + 4 * u32(index), value, 15)
		testing.expect_value(t, reply, cpu.BUS_READY)
	}
	for _ in 0 ..< 3 {
		cpu.cons32_devices_tick(devices)
		if serve_adapter(system) {
			cpu.cons32_devices_tick(devices)
		}
	}
	return adapter_word(system, 0x14)
}

@(test)
disk_slot_serves_and_saves :: proc(t: ^testing.T) {
	temp, temp_error := os.temp_directory(context.temp_allocator)
	directory, error := os.make_directory_temp(temp, "cons32-slot-*", context.temp_allocator)
	if !testing.expect_value(t, temp_error, nil) || !testing.expect_value(t, error, nil) {
		return
	}
	defer os.remove_all(directory)
	path := strings.concatenate({directory, "/user0.vhd"}, context.temp_allocator)
	odd := strings.concatenate({directory, "/odd.vhd"}, context.temp_allocator)
	image := make([]byte, 4 * 512)
	defer delete(image)
	image[3 * 512] = 0x3C
	testing.expect_value(t, os.write_entire_file(path, image), nil)
	testing.expect_value(t, os.write_entire_file(odd, image[:700]), nil)

	system: Machine
	if !testing.expect(t, init(&system)) {
		return
	}
	defer destroy(&system)
	if !testing.expect(t, load_native(&system, PAIRS_IMAGE)) {
		return
	}
	testing.expect(t, !mount_disk_slot(&system, 2, odd, false))
	testing.expect(t, !mount_disk_slot(&system, 0, path, false))
	testing.expect(t, mount_disk_slot(&system, 2, path, false))
	testing.expect(t, !mount_disk_slot(&system, 2, path, false))
	testing.expect_value(t, command(t, &system, 2, {0, 0, 0}), 2) // the mount's unit attention
	testing.expect_value(t, command(t, &system, 2, {0x25, 0, 0}), 2)
	testing.expect_value(t, buffer_word(&system), 0x0300_0000)

	// A host hold ends immediately before a fresh batch. No intervening
	// guest edge is needed to notice the already posted read.
	system.adapter_hold = true
	testing.expect_value(t, command(t, &system, 2, {0x28, 0x0300, 0x01}), 1)
	held, _, _ := batch_edges(&system, 10)
	testing.expect_value(t, held, 10)
	testing.expect(t, adapter_pending(&system))
	system.adapter_hold = false
	resumed, _, _ := batch_edges(&system, 10)
	testing.expect_value(t, resumed, 10)
	testing.expect(t, !adapter_pending(&system))
	testing.expect_value(t, buffer_word(&system), 0x3C)

	// READ(10) of block 3, then WRITE(10) of a marked buffer to block 1.
	testing.expect_value(t, command(t, &system, 2, {0x28, 0x0300, 0x01}), 2)
	testing.expect_value(t, adapter_word(&system, 0x18), 0)
	testing.expect_value(t, buffer_word(&system), 0x3C)
	cpu.cons32_devices_bus(&system.devices[0], .Write, 0xF0054000, 0xA5, 15)
	testing.expect_value(t, command(t, &system, 2, {0x2A, 0x0100, 0x01}), 2)
	testing.expect_value(t, adapter_word(&system, 0x18), 0)
	testing.expect(t, system.disk_slots[2].changed)
	testing.expect(t, save_disk_slots(&system))
	saved, read_error := os.read_entire_file(path, context.temp_allocator)
	testing.expect_value(t, read_error, nil)
	testing.expect_value(t, len(saved), 4 * 512)
	testing.expect_value(t, saved[512], 0xA5)
	testing.expect_value(t, saved[3 * 512], 0x3C)

	target, slot_path := disk_slot_argument("3=system0.vhd")
	testing.expect_value(t, target, 3)
	testing.expect_value(t, slot_path, "system0.vhd")
	target, slot_path = disk_slot_argument("boot0.vhd")
	testing.expect_value(t, target, 0)
	testing.expect_value(t, slot_path, "boot0.vhd")
}

// A --disk-ro image refuses WRITE(10) with DATA PROTECT and is never written back.
@(test)
disk_slot_read_only :: proc(t: ^testing.T) {
	temp, temp_error := os.temp_directory(context.temp_allocator)
	directory, error := os.make_directory_temp(temp, "cons32-slot-*", context.temp_allocator)
	if !testing.expect_value(t, temp_error, nil) || !testing.expect_value(t, error, nil) {
		return
	}
	defer os.remove_all(directory)
	path := strings.concatenate({directory, "/system0.vhd"}, context.temp_allocator)
	image := make([]byte, 2 * 512)
	defer delete(image)
	testing.expect_value(t, os.write_entire_file(path, image), nil)

	disk: string
	slots: Disk_Slot_Paths
	testing.expect(t, !disk_option(&disk, &slots, "boot0.vhd", true))
	testing.expect(t, disk_option(&disk, &slots, strings.concatenate({"4=", path}, context.temp_allocator), true))
	system: Machine
	if !testing.expect(t, init(&system)) {
		return
	}
	defer destroy(&system)
	testing.expect(t, mount_disk_slots(&system, slots))
	testing.expect_value(t, command(t, &system, 4, {0, 0, 0}), 2) // the mount's unit attention
	cpu.cons32_devices_bus(&system.devices[0], .Write, 0xF0054000, 0xA5, 15)
	testing.expect_value(t, command(t, &system, 4, {0x2A, 0x0100, 0x01}), 2)
	testing.expect_value(t, adapter_word(&system, 0x18), 2) // CHECK CONDITION
	testing.expect_value(t, command(t, &system, 4, {0x03, 18, 0}), 2)
	testing.expect_value(t, buffer_word(&system) >> 16 & 0xF, 7) // DATA PROTECT
	testing.expect(t, !system.disk_slots[4].changed)
	testing.expect(t, save_disk_slots(&system))
	saved, read_error := os.read_entire_file(path, context.temp_allocator)
	testing.expect_value(t, read_error, nil)
	testing.expect_value(t, saved[512], 0)
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
