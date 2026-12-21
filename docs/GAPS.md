<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Gaps after feat/mega

This is what still stands between the `feat/mega` branch and the machine the owner asked for:
every program in user mode with its own 4 GiB address space, devices reached through VxD
drivers, and the MiSTer on the I/O adapter. Each gap names where it is recorded and what closes
it. Remove a gap from this list in the change that closes it.

## Implemented on the protected branch

- MMU microcode with resumable user exits, RESUME, SYSCALL, restartable user instructions and
  4 GiB user address checks
  ([ADR 0073](adr/0073-user-mode-default-and-restartable-instructions.md)).
- A private pair page and allocation cursor for each protected process, preserved across user exits.
- A protected process per task: its own page table, its own frames, freed at exit, and stack,
  image and heap pages mapped on first touch ([kernel v16](../spec/abi/kernel-v16.md),
  [kernel v17](../spec/abi/kernel-v17.md),
  [kernel v18](../spec/abi/kernel-v18.md), `kernel/protected/`).
- Trapped-device (VxD) drivers for the sound page, keyboard and pointer, the file calls, Graphics
  V2, narrow accesses, line and rectangle operations and kernel-mediated sequencer jobs
  ([ADR 0069](adr/0069-resumable-protected-entry.md), [ADR 0076](adr/0076-driver-requests.md)).
- The I/O adapter in the specification, the C model, the emulator (`--disk N=FILE`,
  `--disk-ro`) and the kernel ([ADR 0074](adr/0074-scsi-style-io-adapter.md),
  [peripherals v15](../spec/devices/mmio-v15.md)), and its RTL in both MiSTer cores, where the
  kernel's file system now runs on it too.
- The default kernel starts the session, shell commands and demos as protected processes.
  A supervisor-only launch flag selects a physical task for designated tests. Threads share
  their program's mappings and have private stacks ([kernel v19](../spec/abi/kernel-v19.md)).
  [ADR 0073](adr/0073-user-mode-default-and-restartable-instructions.md) includes the
  acceptance proposal for owner review.
- The [GUI and demo measurements](research/protected-v2-batching.md) are from the protected default.

## 5. Verify a protected program on the physical MiSTer

- The GUI and demos pass in the emulator. The MMU and protected-kernel suites cover both
  16 and 32 MiB on the model and in compact RTL.
- Verify a protected boot on the board with the separately staged test bundle. Keep
  existing cores and disks intact. Record evidence from a running protected program.

## 6. The I/O adapter's remaining steps

- The kernel uses target 0 only, one block per command (`kernel/scsi.c`, `kernel/disk.c`).
  Mounting each ready target at its own mount point, the boot0/system0/user0 split and a target
  argument for `DiskRead` are ADR 0074 step 6.
- Multi-block transfers through the COPY channel (ADR 0074, "A small command set"; peripherals
  v15 "later step").
- A "media changed" notice so the kernel remounts after UNIT ATTENTION: wanted by the owner, not
  yet built.
- The adapter RTL is in both cores (ADR 0074 step 7, `fpga/io/cons32_adapter*.sv`), but no board
  has run it. To check there: the boot ROM indices (`boot0.rom` to the native loader at index 00,
  `boot1.rom` to the microcode loader at index 40) are unconfirmed; the board must boot from a
  folder holding only `boot0.vhd`, `system0.vhd` and `user0.vhd`. Then the v9 alias at
  `F0054200` goes. Until S0 is mounted, target 0 and the alias have no medium (mmio-v15 R8).
- The compact profile is now detected by SYSTEM_FEATURES == 24 (mmio-v15 R7). Software built
  against the old value 8 must be rebuilt. A mask test of the low bits moved `timer_arm` into a
  fetch slot where the kernel alarm timing test fails: that test is sensitive to code layout.
- The data link on target 15, the UART and PPP (ADR 0074 step 8).
- The owner ruled out snapshot support for new devices: do not add it.

## 7. Smaller items

- `feat/mega` has not run on the MiSTer as a whole. The compact core with the adapter fits at
  92% of ALMs (+751). Only one of five seeds (8) meets timing; the others miss by up to 0.17 ns
  in the scaler (`ascal`), the LED synchronizer and the synth `tail` path, outside the adapter.
  The build script's isolation check reports 32 unexpected paths, the same as before the adapter.
- Two full-MiSTer RTL scripts stop before their RTL run, with or without the adapter:
  `fpga/test/system-io-test.sh` (the `io_cpu_trace` oracle cannot load the image; it still
  expects C32U v3 microcode) and `fpga/test/mister-machine-test.sh` (its `sound_cpu_trace`
  oracle exits nonzero). Neither is part of `make test`.
- ADR 0070's graphics lock tracker (`kernel/graphics_locks.c`) is a prototype.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
