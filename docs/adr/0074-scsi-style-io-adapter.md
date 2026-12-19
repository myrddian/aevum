<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0074. A SCSI-2-style adapter for disks and a data link

Status: proposed. Would supersede [0023](0023-32mib-disk.md) once accepted.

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

### One adapter, eight targets

The next peripherals version (v15 at the time of writing) adds a host adapter in the disk page,
from `F0054210`. Software selects a target ID 0–7 (LUN 0 only), writes a command descriptor
block (CDB) of up to 12 bytes, and issues it. The adapter runs the command against that target
and ends with a SCSI status byte: GOOD (`00`), CHECK CONDITION (`02`) or BUSY (`08`). A CHECK
CONDITION latches a sense key, ASC and ASCQ for REQUEST SENSE. Completion raises IRQ source 3,
as the disk does today. A target that does not exist ends with a selection timeout in STATE,
not a SCSI status.

| Register | Meaning |
|---|---|
| TARGET | ID 0–7 of the next command |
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
  line, so the link never holds the adapter while a disk command waits. It is a pipe, not a
  network stack. SCSI-2 also makes SEND DIAGNOSTIC mandatory for this type. It is left out.

Errors use SCSI-2 sense keys and codes:

| Condition | Sense key | ASC |
|---|---|---|
| Unknown opcode | ILLEGAL REQUEST (`5`) | `20`, invalid command operation code |
| LBA past the end | ILLEGAL REQUEST | `21`, logical block address out of range |
| More than one block, or more than 512 bytes | ILLEGAL REQUEST | `24`, invalid field in CDB |
| No image in a disk slot | NOT READY (`2`) | `3A`, medium not present |
| First command after an image is mounted | UNIT ATTENTION (`6`) | `28`, medium may have changed |
| Write to a read-only image | DATA PROTECT (`7`) | `27`, write protected |
| Backend failure | MEDIUM ERROR (`3`) | `11` on a read, `0C` on a write |

UNIT ATTENTION matters because the OSD can swap an image under a running machine. The kernel
then drops its cached table and remounts.

A transfer moves one 512-byte block per command through the buffer. A length of 0 moves nothing
and ends GOOD. A later version can widen it, up to the 32 sectors of one `hps_io` request, or
feed the existing sector-to-RAM COPY channel
([peripherals v12 system](../../spec/devices/mmio-v12-system.md)), without changing the command
model.

### What backs the targets

| Target | Emulator | MiSTer |
|---|---|---|
| 0–3, disks | `--disk FILE` for target 0, `--disk N=FILE` for others | `hps_io` disks 0–3, OSD slots `S0`–`S3` |
| 6, data link | A TCP socket chosen on the command line | The core UART, with RTS/CTS |

An emulator image may be any non-zero multiple of 512 bytes. On MiSTer, `hps_io` takes `VDNUM`
4, and the configuration string lists the UART speeds.

In the emulator the hardware model does no I/O. Media leave the device array: the host serves
each disk through the existing request and reply calls (`cons32_disk_request` and
`cons32_disk_reply` in `cons32_devices.h`), widened with a target ID. The link's FIFOs stay in
device state, and the Odin host moves bytes between them and the socket between guest edges.

On MiSTer each listed speed has a fixed divisor, chosen by comparing `uart_speed` with the
list. Nothing divides at run time. Disk images live on the SD card, which MiSTer Linux already
shares over the network. That is the first way files get in and out without rebuilding an
image, before any software uses the link.

### Compatibility

The v9 registers at `F0054200–F005420C` stay as an alias for target 0 until the kernel uses
the adapter, then go. SECTORS then reads target 0's real capacity. No boot code reads the disk:
the host loads the boot stage, which carries the kernel (`boot/stage.c`), and the kernel
mounts the disk. The COPY channel's SYSTEM_TARGET stays an LBA on target 0.

Snapshots carry the adapter state, the link FIFOs and each mounted target's identity, not the
media. This drops the 32 MiB medium from the device payload and needs new snapshot and C–Odin
ABI versions.

### The file system

A FAT v4 is needed before a disk past 32 MiB is useful. It is its own decision: either 32-bit
table entries, which also end the kernel's whole-table cache, or a cluster size in the boot
block, which keeps it. The adapter does not wait for it, because it is needed first for several
disks and for the data link. Until then FAT v3 works on any disk of up to 65,536 sectors.

## Migration

Each step lands with its tests and leaves `make test` passing.

1. **Media out of device state.** The C model drops the resident image. The Odin host owns
   each image and answers requests. The disk session replaces its whole-image baseline with a
   record of written sectors. No guest-visible change. Test: the existing disk, session and
   snapshot tests pass, with a smaller snapshot.
2. **Size per image.** SECTORS reports the mounted size, and an LBA at or past it is refused.
   The RTL drops the bit-16 check and widens the latched size. `cons32-disk format` takes a
   size. Test: a 16 MiB and a 32 MiB image both mount and pass `fsck`; LBA SECTORS − 1 reads and
   LBA SECTORS gives status 3, in the C model and in `fpga/test/io_test.sv`.
3. **The adapter in the specification and the C model**, with targets 0–3 and the v9 alias.
   Test: a table-driven component test of every command, every sense row above and the
   selection timeout. The alias tests stay unchanged.
4. **Several disks in the emulator.** `--disk N=FILE` and a `--disk-out` per target. Test: an
   integration test that copies a file between two mounted disks.
5. **The kernel driver.** The kernel uses the adapter, handles UNIT ATTENTION and gives
   `DiskRead` a target, in a new kernel ABI version. Test: the kernel FAT tests on targets 0 and
   1, and `fsck` on both.
6. **The RTL.** `cons32_disk.sv` becomes the adapter. Both `emu.sv` files use `VDNUM` 4 and
   slots `S0`–`S3`. Test: `io_test.sv` replays a C-model trace for each command, the compact
   tests pass, and a fit reports the cost. Then the v9 alias goes.
7. **The data link.** C-model FIFOs and ABI calls, an Odin TCP pump, a kernel driver and a small
   transfer program, then the RTL UART and the configuration string. Test: a C-model loopback
   test, an integration test that sends a file over a local socket, an RTL loopback testbench,
   and on the board a Modem-mode `ATDT` to a host.

## Consequences

- Capacity per disk rises to 2 TiB, the limit of a 32-bit LBA with 512-byte blocks. The file
  system sets the real limit until FAT v4.
- The kernel owns the adapter. Programs reach disks and the link through system calls, which
  fits user mode by default ([ADR 0073](0073-user-mode-default-and-restartable-instructions.md)).
- The hardware cost is a CDB register file, a decoder for nine opcodes, a target multiplexer,
  a size and read-only latch per slot, and a UART with two 512-byte FIFOs of one block RAM each.
  A fit measures it before acceptance.
- Snapshots no longer hold the media. A restore needs the same images, which the host checks
  against their recorded identity.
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

## Open questions for the owner

1. Is one block per command enough for the first version, or should READ(10) and WRITE(10)
   stream through the COPY channel from the start? If COPY stays, does SYSTEM_TARGET gain a
   target ID or stay on target 0?
2. How many disk targets on MiSTer? Each adds an OSD slot and an `hps_io` port. `hps_io` allows
   ten.
3. Which MiSTer UART mode is the target: Modem (TCP through MidiLink, no guest network stack),
   PPP (full IP, needs a guest TCP/IP stack) or Console? Which speeds go in the configuration
   string, given about 11 KB/s at 115200 baud?
4. Keep the v9 registers as an alias, or remove them in the same change, since old formats need
   not be kept?
5. What is a mounted target's identity in a snapshot: path and size, or also a content hash?
   Hashing a large image is slow.
6. How does a second disk appear to programs: a drive prefix in paths, a mount point under `/`,
   or raw `DiskRead` only at first?
7. Should the link's "data arrived" event use IRQ source 3 with a STATE bit, or take source 4,
   which the emulator's mailbox holds today?
