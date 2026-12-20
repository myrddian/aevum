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

## What feat/mega already has

- MMU microcode with resumable user exits, RESUME, SYSCALL, restartable user instructions and
  4 GiB user address checks
  ([ADR 0073](adr/0073-user-mode-default-and-restartable-instructions.md)).
- A protected process per task: its own page table, its own frames, freed at exit, stack pages
  mapped on first touch ([kernel v16](../spec/abi/kernel-v16.md),
  [kernel v17](../spec/abi/kernel-v17.md), `kernel/protected/`).
- Trapped-device (VxD) drivers for the sound page, keyboard and pointer, the file calls, Graphics
  V2 and block moves into device pages, with driver requests for what a trap cannot carry
  ([ADR 0069](adr/0069-resumable-protected-entry.md), [ADR 0076](adr/0076-driver-requests.md)).
- The I/O adapter in the specification, the C model, the emulator (`--disk N=FILE`,
  `--disk-ro`) and the kernel ([ADR 0074](adr/0074-scsi-style-io-adapter.md),
  [peripherals v15](../spec/devices/mmio-v15.md)), and its RTL in both MiSTer cores, where the
  kernel's file system now runs on it too.

## 1. Programs do not run in user mode by default

- `start_program` in `kernel/load.c` still makes privileged physical tasks for every program the
  shell or the loader starts. Only the protected test kernel (`tests/kernel/protected/main.c`)
  calls `protected_run`, and `kernel/protected/` is not linked into the default kernel.
- ADR 0073 is still *proposed*. Its section "Programs run in user mode by default" sets three
  conditions for the flip: the restart rules pass in RTL, emulator and model (done); graphics,
  sound and input work from user mode (mostly done, see gap 4); per-process pair-heap state
  (gap 2).
- Closes when: the default kernel links the protected code, the shell and loader start programs
  as protected processes, a launch flag keeps privileged programs possible, ADR 0073 is
  accepted, and every demo and the GUI still pass their tests.

## 2. Pair-heap state is not per process

- HP and the pair context scratch sit outside the trap frame, and PAIRSET is privileged
  (ADR 0073 condition 3). `kernel/pairs.c` keeps one state; `kernel/protected/` does not save
  or restore it.
- Closes when: each protected process has its own pair heap, switched with the task, and a test
  runs two protected programs that both use pairs.

## 3. A protected program uses a small fixed slice of its 4 GiB

- The loader maps a fixed layout ([kernel v16](../spec/abi/kernel-v16.md), "Virtual address"
  table): an image of at most 3 MiB from `00010000`, a parameter page, and two 16 KiB stacks.
  Everything else is unmapped. More than one 4 MiB leaf is listed as not in v16.
- Missing, per kernel v17 "Not in this release": demand paging of the image, the heap and
  memory-mapped files; a heap that grows; stacks that grow past their range; reclaiming stack
  pages before the task ends.
- Protected programs are not linked with the C library: its start-up and heap use services a
  protected task is refused (kernel v16).
- Closes when: a protected program can allocate and free memory well beyond physical RAM's
  current use through a heap that maps pages on first touch, the C library links for protected
  programs, and a test maps and touches pages above 4 MiB and far up the address space.

## 4. VxD drivers do not cover every device use

From kernel v17 "Not in this release":

- Byte blocks and rectangle operations (MOVER, FILLR) at device pages.
- Narrow (byte and halfword) and block device accesses.
- Drivers for the CSC DMA banks, which take physical addresses and need the doorbell
  translation of ADR 0069.
- Wrappers for the sequencer jobs (ADR 0075).

A protected program that uses any of these ends at that access. Closes when: each has a driver
or emulation with a test in `tests/kernel/protected/`, run by `make test-mmu-kernel-model` and
`sh fpga/test/compact/test.sh --mmu`.

## 5. Protected mode has not run on the board or with real programs

- VxD and the protected kernel are tested on the C model, the emulator and the Verilator model of
  the compact core (`sh fpga/test/compact/test.sh --mmu`, 16 MB and 32 MB RAM). No protected
  program has run on the MiSTer.
- The tests use the protected test program, not the demos or the GUI.
- Closes when: the demos and the GUI run as protected processes in the emulator, and a build
  of `feat/mega` boots on the MiSTer and runs a protected program there. Ask the owner before
  loading anything on the board, and add files only: never change or delete existing cores or
  disks on it.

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
