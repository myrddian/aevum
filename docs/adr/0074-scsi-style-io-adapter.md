<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0074. A SCSI-2-style adapter for disks and a data link

**Status:** Accepted by the owner on 2026-12-20. Supersedes [0023](0023-32mib-disk.md).

## Context

The block medium is one fixed 32 MiB disk. On MiSTer nothing else moves data in or out of a
running machine.

- **Capacity.** The LBA register at `F0054200` is 32 bits wide, but `fpga/io/cons32_disk.sv:45`
  rejects any LBA with a bit above 15 set, SECTORS reads a constant 65,536 (`cons32_disk.sv:71`,
  [peripherals v9](../../spec/devices/mmio-v9.md)), and a host refuses any image that is not
  exactly 33,554,432 bytes ([peripherals v8](../../spec/devices/mmio-v8.md)). This is the owner's
  2026-11-28 choice in ADR 0023. On MiSTer a smaller image already mounts: `cons32_disk.sv:77`
  latches its size, so LBAs past its end fail with status 4 while SECTORS still reads 65,536.
- **The medium lives in device state.** The C model keeps the whole 32 MiB image inside the
  canonical device array (`CONS32_DISK_OFFSET`, `hardware/include/cons32_devices.h:22`), so
  every snapshot carries it ([snapshot v18](../../spec/snapshots/format-v18.md), "medium
  mirror"). The host's disk session keeps a second full copy as its baseline
  (`simulator/machine/disk_session.odin`). Neither scales past a few tens of MiB.
- **The file system has the same limit.** [FAT v3](../../spec/disk/fat-v3.md) uses one-sector
  clusters and 16-bit table entries, so the highest cluster it can name is `FFFD` and it
  cannot use a sector past 65,533. The kernel caches the whole table and refuses more than
  65,536 sectors (`kernel/fs.h:27`). The geometry is already data in the boot block.
- **One unit.** There is no way to name a second disk. Both `emu.sv` files declare one virtual
  disk (`sd_lba[1]`, `fpga/mister/compact/emu.sv:39`). The template's `hps_io` serves up to
  ten (`VDNUM` 1–10, `sys/hps_io.sv:27`), each with its own 32-bit `sd_lba`, `sd_rd`, `sd_wr`,
  `sd_ack` and `sd_blk_cnt` (`hps_io.sv:162–166`). `img_mounted` has one bit per disk, and the
  single `img_size` and `img_readonly` are valid only with the active mount bit
  (`hps_io.sv:157–159`), so the core latches them per disk. One request may cover up to
  16 KiB, 32 sectors (`hps_io.sv:163`).
- **The kernel is not on the disk.** The host loads `kernel.c32n` at 0. It is the boot stage
  (`boot/stage.c`, [ELF v1](../../spec/abi/elf-v1.md#the-kernel-object)), which embeds the
  kernel as one relocatable object, places it below the stack slots at the top of RAM, relocates
  it and calls its entry. The kernel then mounts the disk. On MiSTer the owner loads three files
  by hand from the OSD: the disk, the native image, then the microcode, which starts the CPU.
  Main_MiSTer can do this alone: at core start `user_io_init()` sends `boot0.rom`–`boot3.rom`
  from the core's folder with index `i << 6`, then mounts `boot0.vhd`–`boot3.vhd` into slots
  0–3. Our core does not decode those indices yet.
- **No data path on MiSTer.** Files reach the board only inside a disk image prepared before
  boot. The emulator has two host-only paths: the one-word mailbox at `F0055000` with IRQ
  source 4 (`hardware/devices/bus.c:18`, [peripherals v1](../../spec/devices/mmio-v1.md)), and
  the MCP workspace bridge in guest RAM ([workspace v1](../../spec/abi/workspace-v1.md)). The
  RTL implements neither.
- **MiSTer already has a serial line to Linux.** `sys_top.v:560` connects the core's UART pins
  to `cyclonev_hps_interface_peripheral_uart`, the HPS UART that MiSTer Linux uses as a serial
  port. It is separate from the User I/O port, which `sys_top.v:1670–1684` drives from
  `USER_OUT` alone, so both can be used at once. The core still implements the bit-level UART
  itself, with RTS and CTS available (`sys/emu_ports.vh:144–149`). `hps_io` reports the OSD's
  choice as `uart_mode` and a 32-bit baud rate `uart_speed` (`hps_io.sv:199–200, 593–597`).
  The OSD's UART menu appears only when the second field of the core's configuration string
  lists speeds, for example `UART115200:230400`, at most ten (Main_MiSTer `user_io.cpp`,
  `parse_config`). Ours is empty (`compact/emu.sv:52`), and `emu.sv:104` ties the UART outputs
  to zero. The Linux side then offers, without new software:
  - **Modem**: MidiLink answers Hayes `AT` commands, and `ATDT host:port` opens a TCP stream;
  - **PPP**: `pppd` gives the core an IP link, which needs a TCP/IP stack in the guest;
  - **Console**: a Linux login shell on the line.

  The core sees the same `uart_mode`, 1, for PPP and Modem. MiSTer's documentation uses 115200
  baud, 8N1, RTS/CTS for PPP and Console. That is about 11 KB/s, or 45 ms per 512 bytes. None of
  this has been tried with CONS-32.

The owner wants a SCSI-2-like interface: one command model for any number of disks, and the
same model for other devices later. Hardware stays capable but simple: the adapter decodes a
few commands and moves blocks. Software does the rest.

## Decision

### One adapter, sixteen IDs

The next peripherals version (v15 at the time of writing) adds a host adapter in the disk page,
from `F0054210`. Software selects a target ID 0–15 (LUN 0 only), writes a command descriptor
block (CDB) of up to 12 bytes, and issues it. The adapter runs the command against that target
and ends with a SCSI status byte: GOOD (`00`), CHECK CONDITION (`02`) or BUSY (`08`). A CHECK
CONDITION latches a sense key, ASC and ASCQ for REQUEST SENSE. Completion raises IRQ source 3,
as the disk does today. Sixteen IDs, as on wide SCSI, rather than SCSI-2's eight, so every disk
MiSTer can serve has its own target. A target that does not exist ends with a selection timeout in STATE,
not a SCSI status.

| Register | Meaning |
|---|---|
| TARGET | ID 0–15 of the next command |
| CDB | Three full words. CDB byte n is byte n of the field, so word 0 bits 7–0 hold the opcode |
| ISSUE | Write 1 to start. Refused while busy |
| STATE | Idle, busy, done, or selection timeout |
| SCSI_STATUS | The status byte of the last command |
| RESIDUE | Bytes requested but not transferred |
| Buffer | The existing 512-byte window at `F0054000` |

Fields inside the CDB, and data the adapter returns, such as capacity and sense, keep SCSI's
big-endian layout. The driver swaps them.

The adapter checks only what protects a medium or the bus: the opcode, the LBA against the
capacity, the transfer length and write protection. It ignores reserved CDB bits and the LUN
field. The kernel driver builds correct CDBs and checks everything else.

### A small command set

Every target answers TEST UNIT READY (`00`), REQUEST SENSE (`03`, 18 bytes of fixed-format
sense, response code `70`) and INQUIRY (`12`, 36 bytes of standard data, with the device type
in byte 0).

- **Direct-access targets** (type `00`) add READ CAPACITY(10) (`25`), READ(10) (`28`) and
  WRITE(10) (`2A`). LBAs are 32 bits. READ CAPACITY returns the last LBA, the image size divided
  by 512 minus one, and a block length of 512.
- **A communications target** (type `09`) adds GET MESSAGE(6) (`08`) and SEND MESSAGE(6) (`0A`).
  Their length is the 24-bit field in CDB bytes 2–4, in bytes, here at most 512. The target has
  a 512-byte FIFO each way. SEND MESSAGE ends with BUSY when the transmit FIFO lacks room for
  all its bytes. GET MESSAGE returns what the receive FIFO holds, up to the length, and reports
  the shortfall in RESIDUE. It ends with BUSY when the FIFO is empty. Neither waits for the
  line, so the link never holds the adapter while a disk command waits. It is a byte pipe, not
  a network stack. SCSI-2 also makes SEND DIAGNOSTIC mandatory for this type. It is left out.

The network runs over this pipe as PPP: on MiSTer the line is set to the PPP mode, where
`pppd` on the Linux side gives the machine an IP link. PPP framing, IP and TCP are guest
software, added later. The hardware only moves bytes.

Errors use SCSI-2 sense keys and codes:

| Condition | Sense key | ASC |
|---|---|---|
| Unknown opcode | ILLEGAL REQUEST (`5`) | `20`, invalid command operation code |
| LBA past the end | ILLEGAL REQUEST | `21`, logical block address out of range |
| More than 32 blocks, or a message over 512 bytes | ILLEGAL REQUEST | `24`, invalid field in CDB |
| No image in a disk slot | NOT READY (`2`) | `3A`, medium not present |
| First command after an image is mounted | UNIT ATTENTION (`6`) | `28`, medium may have changed |
| Write to a read-only image | DATA PROTECT (`7`) | `27`, write protected |
| Backend failure | MEDIUM ERROR (`3`) | `11` on a read, `0C` on a write |

UNIT ATTENTION matters because the OSD can swap an image under a running machine. The kernel
then drops its cached table and remounts.

READ(10) and WRITE(10) move up to 32 blocks, 16 KiB, the most one `hps_io` request covers. A
length of 0 moves nothing and ends GOOD. The adapter does not grow a larger buffer. It steps
through the blocks one at a time in the existing 512-byte window, incrementing the LBA itself,
and the system COPY channel ([peripherals v12 system](../../spec/devices/mmio-v12-system.md))
moves each block between the window and RAM with no CPU work. The kernel issues one command and
takes one interrupt per transfer, instead of a command and an interrupt per sector. A transfer
without the channel still works one block at a time, as today, through the window. The RTL
adds a block counter and an LBA increment to the disk controller, and a RAM-to-window direction
and a block count to the channel's disk form, which today only reads. A second 512-byte window,
one more block RAM, would let the host fill one block while the channel drains the other. It is
added only if a measurement on the board shows the host, not the copy, is the limit.

### What backs the targets

| Target | Emulator | MiSTer |
|---|---|---|
| 0, boot | `--disk FILE`, as today | `hps_io` disk 0, OSD slot `S0` |
| 1, system | `--disk 1=FILE` | `hps_io` disk 1, slot `S1` |
| 2, user | `--disk 2=FILE` | `hps_io` disk 2, slot `S2` |
| 3–9, more disks | `--disk N=FILE` | `hps_io` disks 3–9, slots `S3`–`S9` |
| 15, data link | A TCP socket chosen on the command line | The core UART, with RTS/CTS |

Ten disks is the most `hps_io` serves (`VDNUM` 10), and the machine supports all of them. IDs
10–14 are left free. An emulator image may be any non-zero multiple of 512 bytes. The
configuration string lists the UART speeds.

The images are named for their role: `boot0.vhd`, `system0.vhd` and `user0.vhd`. Main_MiSTer
mounts only `boot0.vhd`–`boot3.vhd` by name at core start. The system and user slots use `SC`
entries in the configuration string, which store the image last mounted in a slot in a
`<core>.s<n>` file and mount it again at the next start, so they are picked once from the OSD.

In the emulator the hardware model does no I/O. Media leave the device array: the host serves
each disk through the existing request and reply calls (`cons32_disk_request` and
`cons32_disk_reply` in `cons32_devices.h`), widened with a target ID. The link's FIFOs stay in
device state, and the Odin host moves bytes between them and the socket between guest edges.

On MiSTer the UART takes the fastest speeds the HPS side accepts. The configuration string
lists up to ten, from 115200 baud upwards: 230400, 460800 and 921600, and above that the rates a
board test shows the HPS UART and `pppd` sustain. The core's bit clock is a phase accumulator
loaded from `uart_speed`, so any listed speed is within a fraction of a percent and nothing
divides at run time. At 921600 baud the link moves about 90 KB/s.

Disk images live on the SD card, which MiSTer Linux already shares over the network. That is
the first way files get in and out without rebuilding an image, before any software uses the
link.

### The boot disk

Target 0 is the boot disk. It is the disk the emulator mounts today, so existing images and
scripts keep their meaning. The kernel moves onto it, as the file `KERNEL` in its root
directory, which programs see as `/BOOT/KERNEL`: the same relocatable kernel object the boot
stage embeds now. FAT v3 already has subdirectories and 40-byte names.

The boot stage becomes a loader. It keeps its placement and relocation, and drops the embedded
kernel. It waits for target 0 to be ready, polling TEST UNIT READY through UNIT ATTENTION and
NOT READY, because on MiSTer the disk mounts after the ROM files are sent. It then reads the
boot block, finds `KERNEL` in the root directory of target 0 with a read-only FAT v3 reader,
loads the object, relocates it and calls its entry as today. When `KERNEL` is missing or fails
to load or relocate, it prints why and tries `KERNEL.OLD`, so a bad kernel can be undone
without the host tool. When both fail it prints `boot: ` and the reasons and halts with `BOOT`,
as today. It never writes. Installing a kernel renames `KERNEL` to `KERNEL.OLD` first.

| Machine | Loader | Microcode | Boot disk |
|---|---|---|---|
| Emulator | `--native`, as the boot stage today | As today | `--disk FILE` |
| MiSTer | `boot0.rom`, index `00` | `boot1.rom`, index `40`, sent second, so it starts the CPU | `boot0.vhd`, slot 0 |

The core maps index `00` to the native loader and `40` to the microcode loader. The OSD entries
F1–F3 and S0 stay for manual loading and override the files. Main_MiSTer sends the `.rom` files
before it mounts the `.vhd` files, and the loader waits for the disk. On the board this
replaces the three manual steps: the core starts with the loader, the microcode and the boot
disk, and the system and user disks it remembers.

The three roles mount as one tree:

| Disk | Role | Mount point |
|---|---|---|
| `system0.vhd`, target 1 | The whole system: programs, libraries, sources, demos | `/` |
| `boot0.vhd`, target 0 | The loader's kernels and nothing else | `/BOOT` |
| `user0.vhd`, target 2 | The user's own files | `/HOME` |
| Targets 3–9 | Any other disk | `/DISK3`–`/DISK9` |

With target 0 alone, as every image is today, it holds everything and mounts at `/`, and its
kernel is `/KERNEL`. So one disk still boots, and the split is a choice of how images are built.
A `/dev` tree for devices is later work and not part of this decision.

### Snapshots

A machine snapshot never carries a disk. It holds the adapter state, the link FIFOs and, for each
mounted target, an identity: the image path, its size and a write generation that the host
increments whenever it writes the image. Disks are saved separately, when the user chooses, by
copying the image. The host may offer to bundle the boot disk into a snapshot on request, as a
separate file beside it.

A restore checks each identity. When an image differs, the host warns and raises UNIT ATTENTION
on that target, so the kernel drops its cached table and remounts instead of writing through
stale state. This drops the 32 MiB medium from the device payload, makes snapshot size
independent of disk size, and needs new snapshot and C–Odin ABI versions.

### Compatibility

The v9 registers at `F0054200–F005420C` stay as an alias for target 0 until the kernel and the
loader use the adapter, then go. SECTORS then reads target 0's real capacity. The COPY channel's
SYSTEM_TARGET gains the target ID beside the LBA. A disk without `KERNEL` still mounts as data.

### The file system

A FAT v4 is needed before a disk past 32 MiB is useful. It is its own decision: either 32-bit
table entries, which also end the kernel's whole-table cache, or a cluster size in the boot
block, which keeps it. The adapter does not wait for it, because it is needed first for several
disks and for the data link. Until then FAT v3 works on any disk of up to 65,536 sectors.

## Migration

Each step lands with its tests and leaves `make test` passing.

1. **Media out of device state and out of snapshots.** The C model drops the resident image.
   The Odin host owns each image and answers requests. The disk session replaces its
   whole-image baseline with a record of written sectors. Snapshots record each target's
   identity instead of its medium. No guest-visible change. Test: the existing disk and session
   tests pass, a snapshot no longer grows with the disk, and a restore against a changed image
   warns and raises UNIT ATTENTION once the adapter exists.
2. **Size per image.** SECTORS reports the mounted size, and an LBA at or past it is refused.
   The RTL drops the bit-16 check and widens the latched size. `cons32-disk format` takes a
   size. Test: a 16 MiB and a 32 MiB image both mount and pass `fsck`; LBA SECTORS − 1 reads and
   LBA SECTORS gives status 3, in the C model and in `fpga/test/io_test.sv`.
3. **The adapter in the specification and the C model**, with disk targets 0–9, multi-block
   transfers through COPY, and the v9 alias.
   Test: a table-driven component test of every command, every sense row above and the
   selection timeout. The alias tests stay unchanged.
4. **The boot disk.** `cons32-disk` writes `KERNEL`, every built image gets it, and the
   boot stage becomes the loader. Test: the emulator boots each image from target 0 with the
   loader alone; a disk without the file halts with `BOOT` and the reason.
5. **Several disks in the emulator.** `--disk N=FILE` and a `--disk-out` per target. Test: an
   integration test that copies a file between two mounted disks.
6. **The kernel driver.** The kernel uses the adapter, handles UNIT ATTENTION, mounts each
   ready target at its mount point, uses multi-block transfers through COPY and gives `DiskRead`
   a target, in a new kernel ABI version.
   Test: the kernel FAT tests on targets 0 and 1, and `fsck` on both.
7. **The RTL.** `cons32_disk.sv` becomes the adapter. Both `emu.sv` files use `VDNUM` 10 and
   slots `S0`–`S9`, and decode the `boot0.rom` and `boot1.rom` indices. Test: `io_test.sv`
   replays a C-model trace for each command, the compact tests pass, a fit reports the cost,
   and the board boots from a folder holding only the three boot files. Then the v9 alias
   goes.
8. **The data link.** C-model FIFOs and ABI calls, an Odin TCP pump, a kernel driver and a small
   transfer program, then the RTL UART and the configuration string. Test: a C-model loopback
   test, an integration test that sends a file over a local socket, an RTL loopback testbench,
   and on the board the Linux login prompt in Console mode, which proves both directions before
   any guest PPP exists.

## Consequences

- Capacity per disk rises to 2 TiB, the limit of a 32-bit LBA with 512-byte blocks. The file
  system sets the real limit until FAT v4.
- The kernel owns the adapter. Programs reach disks and the link through system calls, which
  fits user mode by default ([ADR 0073](0073-user-mode-default-and-restartable-instructions.md)).
- The hardware cost is a CDB register file, a decoder for nine opcodes, a target multiplexer,
  a size and read-only latch per slot, and a UART with two 512-byte FIFOs of one block RAM each.
  A fit measures it before acceptance.
- Snapshots no longer hold the media, so their size no longer depends on the disks. Saving a
  disk is the user's own step. A restore against a changed image warns and forces a remount.
- The kernel lives on the boot disk and the board boots unattended. A new kernel is installed
  by copying one file onto the disk.
- The machine can rebuild and replace its own system. It already compiles its own compiler
  (ADR 0015, `make test-selfhost`). With the kernel a file on `/BOOT` and the system a disk of
  its own, a user can change the kernel or system sources on the machine, build them there and
  install the result, with `KERNEL.OLD` as the way back. The missing piece is building the
  relocatable kernel object with the on-machine linker, which is its own step after this one.
- About 80 scripts and make files pass `--disk FILE`. They keep working because that form
  still names target 0.
- The work touches these files, each change made against the new peripherals specification:
  - **Specification:** a new `spec/devices/` version; successors of
    `spec/snapshots/format-v21.md`, `spec/abi/c-odin-v23.md` and `spec/abi/kernel-v16.md`;
    `spec/devices/mmio-v12-system.md` if COPY gains a target.
  - **C model:** `hardware/devices/disk.c`, `disk.h`, `disk_media.c`, `bus.c`, `devices.c`,
    `internal.h`, `tick_window.c`; `hardware/include/cons32_devices.h` (offsets,
    `CONS32_SECTOR_COUNT`) and `cons32.h` (ABI version); `hardware/cpu/list_system_disk.c`,
    `snapshot_list_check.c`; `hardware/memory/machine_list.c`.
  - **Emulator and host:** `simulator/bindings/cpu.odin`; `simulator/machine/devices.odin`,
    `disk_file.odin`, `disk_session.odin`, `snapshot.odin`, `snapshot_legacy.odin`,
    `io_state.odin`; `simulator/monitor/options.odin`, `devices.odin`, `main.odin`;
    `simulator/desktop/options.odin`; `simulator/debugui/pane_io.odin`; `mcp/cmd/options.odin`,
    `mcp/disk.odin`, `mcp/filesystem.odin`.
  - **RTL:** `fpga/io/cons32_disk.sv`, `cons32_system_io.sv`, `cons32_list_engine.sv`,
    `cons32_list_channel.sv`; `fpga/io/compact/cons32_system_io.sv`, `cons32_csc_system.sv`;
    `fpga/mister/emu.sv`, `fpga/mister/compact/emu.sv` and both `cons32_machine.sv`.
  - **Kernel:** `kernel/disk.c`, `diskread.c`, `disk_file.c`, `geometry.c`, `seq_open.c`,
    `fs.h`; `compiler/runtime/include/cons32.h` (register addresses).
  - **Boot:** `boot/stage.c` and its build rules in the `Makefile`, which stop embedding the
    kernel object and install it on each disk image instead.
  - **Tools:** `toolchain/disk/image.odin`, `geometry.odin`, `main.odin`, `upgrade.odin`;
    `system/tools/fsck.HC`, `fsck_geometry.HC`.
  - **Tests:** `tests/components/test_devices_disk.c`, `cpu_list_disk_test.c`, `device_test.h`;
    `tests/integration/devices.sh`, `disk-read.s32`, `disk_irq/`;
    `simulator/machine/disk_file_test.odin`, `disk_media_snapshot_test.odin`,
    `sequencer_snapshot_test.odin`; `kernel/test/seq_disk_test.c`, `fat_task_test.c`;
    `toolchain/disk/*_test.odin`; `fpga/test/io_test.sv`, `io_guest.c`, `io_cpu_trace.c` and
    `fpga/test/compact/`.
  - **Documents:** `fpga/mister/README.md`, for the image slots and UART setup.

## Alternatives

- **Widen the LBA and size the disk per image.** About a day of work, and it lifts the device
  limit. It does nothing for a second disk or for data in and out. It is steps 1 and 2 above.
- **Multi-unit disk registers plus a separate UART device.** Simpler decoding, but two ad hoc
  devices, and every later device adds another register layout.
- **A descriptor ring with DMA, in the manner of virtio.** Faster and asynchronous, but a bus
  master and queue logic in hardware. The adapter here can grow toward it later.
- **Use the emulator's `F0055000` mailbox for data.** It exists only in the C model, moves one
  word at a time and has no MiSTer backend.

## Open question

Which speeds above 921600 baud does the HPS UART sustain? A board test decides.

Decided by the owner on 2026-12-20:

- Target 0 is the boot disk holding the kernel, with `KERNEL.OLD` as a fallback. The images are
  `boot0.vhd`, `system0.vhd` and `user0.vhd`, mounted at `/BOOT`, `/` and `/HOME`. Other disks
  are mount points, with `/dev` later.
- Support every disk MiSTer can serve, ten.
- The fastest transfer that keeps the RTL small: multi-block commands through the existing
  window and COPY channel, with no larger buffer unless a measurement needs it.
- The fastest UART speeds the board sustains.
- The v9 registers stay as an alias until the kernel and the loader use the adapter.
- Machine snapshots leave disks out, and the user saves disks separately.
- The network is PPP, with TCP/IP as guest software later.
- The link interrupts on a new source 11. Sources 0–10 are all assigned, so the controller's
  PENDING, ENABLE and ACK widen from 11 to 12 bits. Disk completion stays on source 3.

[Physical boot verification](../../fpga/mister/README.md#protected-board-verification)
confirmed automatic loader and microcode delivery, S0 mounting and restoration of both
SC slots across core reloads. The loader polls for readiness, so correctness does not
depend on whether the host mounts S0 before or after the ROM transfers. The test did
not instrument that order. The v9 alias remains until the owner requests removal.
