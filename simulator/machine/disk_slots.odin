/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

package machine

import "core:fmt"
import "core:os"
import cpu "cons32:simulator/bindings"
import "cons32:simulator/hostfile"

// The host media of the I/O adapter's disk slots 1-9 (spec/devices/mmio-v15.md, Media). Slot 0 is
// the resident medium of the disk session. Each image is held in memory, sized by its file, and
// answers the adapter's block requests between edges. A changed image is written back by
// save_disk_slots. The slots stay out of snapshots.

ADAPTER_DISKS :: 10
// The largest image a slot takes: the blocks a 32-bit LBA reaches, within the host's int.
@(private = "file")
SLOT_MAX_BYTES :: min(int(max(u32)) * 512, max(int) - 1)

Disk_Slot :: struct {
	path:      string,
	image:     []byte,
	read_only: bool,
	changed:   bool,
}

// Loads path into slot target, 1 to 9, and mounts it, which latches a unit attention. Prints its
// own error and returns false. A machine without the adapter refuses every slot.
mount_disk_slot :: proc(system: ^Machine, target: int, path: string, read_only: bool) -> bool {
	if target < 1 || target >= ADAPTER_DISKS || system.disk_slots[target].path != "" {
		fmt.eprintfln("%s: disk slot %d is not free", path, target)
		return false
	}
	data, read_error := os.read_entire_file(path, system.allocator)
	if read_error != nil {
		fmt.eprintfln("%s: %s", path, os.error_string(read_error))
		return false
	}
	if len(data) == 0 || len(data) % 512 != 0 || len(data) > SLOT_MAX_BYTES {
		fmt.eprintfln("%s: a disk image must be a non-zero multiple of 512 bytes, not %d", path, len(data))
		delete(data, system.allocator)
		return false
	}
	flags := u32(cpu.MEDIUM_READ_ONLY) if read_only else 0
	if cpu.cons32_adapter_mount(&system.devices[0], u32(target), u32(len(data) / 512), flags) == 0 {
		fmt.eprintfln("%s: this machine has no I/O adapter, or it is busy", path)
		delete(data, system.allocator)
		return false
	}
	path_copy, path_error := make([]byte, len(path), system.allocator)
	if path_error != nil {
		delete(data, system.allocator)
		return false
	}
	copy(path_copy, path)
	system.disk_slots[target] = {path = string(path_copy), image = data, read_only = read_only}
	return true
}

// The hosts' --disk N=FILE and --disk-ro N=FILE images by slot. Index 0 stays empty: --disk FILE
// names slot 0, the resident medium.
Disk_Slot_Paths :: struct {
	path:      [ADAPTER_DISKS]string,
	read_only: [ADAPTER_DISKS]bool,
}

// Splits a --disk value: N=FILE names slot N, 0 to 9, and any other value is the file of slot 0,
// the resident medium.
@(private)
disk_slot_argument :: proc(value: string) -> (target: int, path: string) {
	if len(value) > 2 && value[1] == '=' && value[0] >= '0' && value[0] <= '9' {
		return int(value[0] - '0'), value[2:]
	}
	return 0, value
}

// Records one --disk value: FILE or 0=FILE in disk, N=FILE in slot N. Records a --disk-ro value
// when read_only is set, which must name a slot from 1 to 9. Returns false for an empty path, a
// read-only slot 0 or a slot already named.
disk_option :: proc(disk: ^string, slots: ^Disk_Slot_Paths, value: string, read_only := false) -> bool {
	target, path := disk_slot_argument(value)
	slot := disk if target == 0 else &slots.path[target]
	if path == "" || slot^ != "" || (read_only && target == 0) {
		return false
	}
	slot^ = path
	slots.read_only[target] = read_only
	return true
}

// Mounts each named slot. Call it after the program or snapshot is in place, so each mount's unit
// attention reaches the running machine.
mount_disk_slots :: proc(system: ^Machine, slots: Disk_Slot_Paths) -> bool {
	for path, target in slots.path {
		if path != "" && !mount_disk_slot(system, target, path, slots.read_only[target]) {
			return false
		}
	}
	return true
}

@(private)
adapter_pending :: proc(system: ^Machine) -> bool {
	target, lba, tag: u32
	return cpu.cons32_adapter_request(&system.devices[0], &target, &lba, &tag, nil) != 0
}

// Answers the adapter's pending block request from the slot's image and returns true, or returns
// false when none is pending. A request for a slot without an image fails as a medium error. A host
// that sets adapter_hold answers requests itself, holding its medium as long as it likes.
serve_adapter :: proc(system: ^Machine) -> bool {
	if system.adapter_hold {
		return false
	}
	target, lba, tag: u32
	block: [512]byte
	command := cpu.cons32_adapter_request(&system.devices[0], &target, &lba, &tag, &block[0])
	if command == 0 {
		return false
	}
	slot := &system.disk_slots[target] if target < ADAPTER_DISKS else nil
	start := int(lba) * 512
	ok := slot != nil && slot.image != nil && start + 512 <= len(slot.image)
	ok = ok && !(command == cpu.ADAPTER_WRITE && slot.read_only)
	if ok && command == cpu.ADAPTER_READ {
		copy(block[:], slot.image[start:][:512])
	} else if ok {
		copy(slot.image[start:][:512], block[:])
		slot.changed = true
	}
	answered := cpu.cons32_adapter_reply(&system.devices[0], target, lba, tag, u32(ok), &block[0])
	assert(answered != 0)
	return true
}

// Writes every changed image back to its file. Prints its own errors and returns false on any.
save_disk_slots :: proc(system: ^Machine) -> bool {
	ok := true
	for &slot in system.disk_slots {
		if !slot.changed {
			continue
		}
		write_error := hostfile.write_replace(slot.path, slot.image)
		if write_error != nil {
			fmt.eprintfln("%s: %s", slot.path, os.error_string(write_error))
			ok = false
			continue
		}
		slot.changed = false
	}
	return ok
}

@(private)
unmount_disk_slots :: proc(system: ^Machine) {
	for &slot in system.disk_slots {
		delete(slot.path, system.allocator)
		delete(slot.image, system.allocator)
		slot = {}
	}
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
