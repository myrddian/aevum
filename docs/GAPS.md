<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Gaps after feat/mega

All seven items in the original list are closed for the requested scope. Normal programs
run in user mode with a 4 GiB address space per program. VxD services mediate device
access and the MiSTer boots from the I/O adapter. ADR 0073 awaits owner acceptance.
The v9 alias and the separate data link decision remain with the owner.

## Implemented on the protected branch

- MMU microcode with resumable user exits, RESUME, SYSCALL, restartable user instructions and
  4 GiB user address checks
  ([ADR 0073](../archive/adr/0073-user-mode-default-and-restartable-instructions.md)).
- A private pair page and allocation cursor for each protected process, preserved across user exits.
- A protected address space per program with frames released on exit. It has stack,
  image and heap pages mapped on first touch ([kernel v16](../spec/abi/kernel-v16.md),
  [kernel v17](../spec/abi/kernel-v17.md),
  [kernel v18](../spec/abi/kernel-v18.md), `kernel/protected/`).
- Trapped-device (VxD) drivers for the sound page, keyboard and pointer, the file calls, Graphics
  V2, narrow accesses, line and rectangle operations and kernel-mediated sequencer jobs
  ([ADR 0069](../archive/adr/0069-resumable-protected-entry.md), [ADR 0076](../archive/adr/0076-driver-requests.md)).
- The I/O adapter in the specification, the C model, the emulator (`--disk N=FILE`,
  `--disk-ro`) and the kernel ([ADR 0074](../archive/adr/0074-scsi-style-io-adapter.md),
  [peripherals v15](../spec/devices/mmio-v15.md)), and its RTL in both MiSTer cores, where the
  kernel's file system now runs on it too.
- The default kernel starts the session, shell commands and demos as protected processes.
  A supervisor-only launch flag selects a physical task for designated tests. Threads share
  their program's mappings and have private stacks ([kernel v19](../spec/abi/kernel-v19.md)).
  [ADR 0073](../archive/adr/0073-user-mode-default-and-restartable-instructions.md) includes the
  acceptance proposal for owner review.
- The [GUI and demo measurements](../archive/research/protected-v2-batching.md) are from the protected default.
- [Kernel v20](../spec/abi/kernel-v20.md) selects mounted volumes, exposes a target to DiskRead,
  and remounts on UNIT ATTENTION. The full model uses system COPY for multi-block I/O.
  Compact hardware uses the same adapter handshake with the CPU moving each block.
  The data link and v9 removal remain deferred by owner request.
- The [kernel lock tracker](../spec/abi/kernel-v15.md) rejects uploads to held pages
  even when the compact upload port is draining. A live untracked commit blocks valid
  uploads until it retires. Only the full reference device permits shadow comparisons.
- The [I/O](../fpga/test/system-io-test.sh) and [machine](../fpga/test/mister-machine-test.sh)
  RTL tests use [versioned full-core fixtures](../fpga/test/legacy/fixtures.py).
  The I/O trace covers 1,122 lines and 13 host transfers. Native I/O and four lists
  match the model through halt at edge 13,030. Sound matches through 12,000 edges
  with 31 stereo changes. The SDRAM readback and warm restart pass.
- The MMU and protected kernel passed on the model and compact RTL at both 16 and 32 MiB.
  The cold S0 RTL test booted from FAT, ran the shell in user mode and answered `ver`
  by guest clock 28,332,877. The single-disk emulator run reached the shell and the
  split run launched /BIN/GUI.
- [Physical MiSTer verification](../fpga/mister/README.md#protected-board-verification)
  passed on the seed 8 adapter core with the software from `9367faa`. The GUI and
  shell ran protected. A bad user load ended only its task. HELLO then exited normally.
  Two automatic launches reopened all three disks and reached the 1024×768 desktop.

## Hardware evidence and remaining audit findings

The compact seed 8 adapter fit uses 38,692 of 41,910 ALMs, 35,007 registers, 502 of 553
RAM blocks and 68 of 112 DSP blocks. The minimum reported slack is +0.043 ns. Only
seed 8 of five met timing. The bitstream SHA-256 is
`02570182820c49ab6a82c57ea4cbdbc000c8d9a653177f51d471fe7510b72041`.

The separate isolation audit still flags 32 checks, also seen before the adapter.
There are four source/destination groups, each reported for setup and hold at four
corners. All have positive slack. The audit rules remain in force.

| Source | Destination | Minimum slack (ns) |
| --- | --- | ---: |
| Sequencer phase | Native loader address or clear | +2.992 |
| Sequencer phase | ROM loader address or clear | +3.051 |
| Sequencer phase | RAM slot address or data | +2.445 |
| CPU snoop merge | Interrupt pending bit 8 | +2.559 |

## Known gap in Logo

- When My work cannot be saved, **New** in Logo's File menu opens the question whether to
  leave unsaved work behind. Its **Discard** button overlaps the right end of **New**, so a
  double-click there can also press Discard and lose the picture. The keyboard is not
  affected, because the question starts with **Cancel** outlined
  ([Logo workspace](../spec/tools/logo-v1.md#questions)).

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
