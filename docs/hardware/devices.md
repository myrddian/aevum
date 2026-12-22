<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# System devices, interrupts, storage and input

The system devices are the small peripherals every ÆVUM 32 program relies on: the interrupt controller, two timers and the timebase, the input event queue, the I/O adapter for storage, the startup text console and a handful of identity registers. They sit in one memory-mapped input/output (I/O) range below the ROM, and the CPU reaches them with ordinary loads and stores. This page explains how they are laid out, how they talk to the CPU, and how the kernel and the file system build on them. Graphics and sound have their own pages: [graphics](graphics.md) and [sound](sound.md).

## The device range

Devices occupy `F004B000`–`F005FFFF`. Each device owns a 4 KiB page, so an address names its device by bits 31:12. Addresses inside a page that name no register return a bus ERROR. The CPU addresses the range physically. No user page maps a device, so a program in user mode reaches a device only through the kernel: a user access to a device address is a fault that the kernel's driver for that device checks and performs, or refuses ([kernel v17](../../spec/abi/kernel-v17.md)). The device always sees the physical address.

| Address | Device | Notes |
| --- | --- | --- |
| `F0050000`–`F00503FF` | Palette, 256 words | Part of [graphics](graphics.md) |
| `F0051000`–`F0051008` | [Input FIFO](#input) | Three read-only words |
| `F0052000`–`F0052018` | [Timers 0 and 1](#timers-and-the-scheduling-tick) | Three words each, 16 bytes apart |
| `F0054000`–`F005422C` | [I/O adapter](#the-io-adapter) | 512-byte buffer, the four [v9 registers](#the-v9-registers), then the adapter's seven |
| `F0055000`–`F0055008` | [Mailbox](#mailbox) | Compatibility profiles only. ERROR on V2 |
| `F0056000`–`F0056008` | [Startup console](#startup-text-console) controls | MODE, CURSOR, CURSOR_STYLE |
| `F0057000`–`F00582BF` | Startup console text RAM | 80 × 30 cells of two bytes |
| `F005A000`–`F005A008` | [Interrupt controller](#interrupt-controller) | PENDING, ENABLE, ACK |
| `F005B000`–`F005BFFF` | Sound | See [sound](sound.md) |
| `F005C000`–`F005C3FF` | Graphics registers | See [graphics](graphics.md) |
| `F005D000` | [RAM_SIZE](#machine-identity-and-capability-probing) | Read only |
| `F005E018` | [SYSTEM_FEATURES](#machine-identity-and-capability-probing) | Read only |
| `F005E100`, `F005E180` | Two list engines (DMA) | See [graphics](graphics.md) and [the V2 contract](../../spec/devices/mister-compact-v2.md#dma) |

Graphics also owns a block-RAM window at `F0250000`–`F02BFFFF`, outside this range. The whole bus map is in [bus memory v9](../../spec/bus/memory-v9.md#address-map).

On the board, the central service controller (CSC) decodes every address once and routes device accesses to four peripheral slots: graphics, sound, storage and system. The system slot holds the input FIFO, timers, console and interrupt controller. The CSC answers fixed values (`RAM_SIZE`, `SYSTEM_FEATURES`), holes and retired windows itself. CPU requests get a registered reply, so the CPU never sees a live device output. The exact decode is in [the CSC map](../../fpga/mister/csc-map.md). See [The CSC serves the bus](../decisions.md#the-csc-serves-the-bus-owner).

### Access rules

- **Registers** take aligned full-word accesses only. **Buffer windows** (the adapter's buffer, text RAM, palette) take any of the four byte lanes, like RAM.
- **Timing.** In the reference emulator a device access takes two edges: one to issue and latch, one for READY, with no wait edge. A RAM access takes three. On the board the CSC adds its own service latency, so software must not count edges to a device.
- **No device pauses another.** A busy device withholds READY only for its own accesses. See [Local backpressure](../decisions.md#local-backpressure).
- **The C model** holds all device state in one explicitly laid-out little-endian byte array, separate from the SDL host. See [Memory-mapped devices as a byte array](../decisions.md#memory-mapped-devices-as-a-byte-array).

### Responses and refusals

A device access ends in one of three ways.

| Response | Meaning | What changes |
| --- | --- | --- |
| READY | Success. A read returns data | The access takes effect |
| ERROR | No such register, bad alignment, zero lanes, unmapped hole | Nothing |
| READY + REFUSED, with a code | A mapped register declined this access | Nothing. A refused read returns `FF` in each selected lane |

Refusal codes come from [bus memory v6](../../spec/bus/memory-v6.md):

| Code | Reason | Example |
| --- | --- | --- |
| 1 | Direction | Writing PENDING, reading ACK, writing a timer's remaining count |
| 2 | Width | A byte store to a word register |
| 3 | Value | An adapter ISSUE value other than 1, 2 or 3 |
| 4 | Busy | Touching the adapter's buffer while a command runs |
| 5 | Full | A second outbound mailbox word before the host took the first |
| 6 | Locked | An active Copper bank (graphics) |
| 7 | Sealed | A page held by a pending flip (graphics) |

A device checks the address and lanes first, then width, direction, value and finally resource availability. The per-device tables are in [peripherals v7](../../spec/devices/mmio-v7.md).

### Flagged and strict refusal modes

What the CPU does with a refusal depends on one control bit per task. See the principle [Refusals are visible and recoverable](../decisions.md#principles).

- **Strict** (bit set). The CPU suppresses the instruction and traps with reason 14. The trap frame records the exact bus address and the refusal kind (the code, with bit 8 set for a write) at offset 76.
- **Flagged** (bit clear). The instruction retires normally. The CPU counts the refusal and remembers the first one. A block operation such as `MOVEW` or `OUTW` stops at the refused unit and returns the number of units still outstanding.

| Context selector | Meaning |
| --- | --- |
| `RDCTX 11` / `WRCTX 11` | Sticky refusal count. Writing 0 clears count, address and kind |
| `RDCTX 12`, `13` | First refused address and its kind |
| `RDCTX 14` / `WRCTX 14` | Strict control, bit 0 |
| `RDCTX 18` | Kind of the latest explicit access, 0 for success |

Reset sets strict. The kernel saves the refusal context with each task, starts tasks in flagged mode, and lets a task change mode with `DeviceFaultStrict(0 or 1)`. Device libraries report a flagged refusal as `CONS32_DEVICE_REFUSED` (−33). Instruction fetches treat a refusal as ERROR. The details are in [native ISA v5.1](../../spec/isa/native-v5.1.md#device-refusal-context) and [guest device v1](../../spec/abi/guest-device-v1.md#status-words).

## Interrupt controller

The interrupt controller collects eleven event sources into the CPU's single IRQ input. Each source sets a sticky bit in PENDING. ENABLE chooses which bits may raise the line, and software clears bits by writing ones to ACK.

![Eleven interrupt sources set sticky PENDING bits, each ANDed with its ENABLE bit; any enabled pending bit raises the IRQ line, the CPU enters vector 6 at an instruction boundary, and the kernel handler writes ACK](../diagrams/interrupts.svg)

| Register | Address | Access | Meaning |
| --- | --- | --- | --- |
| PENDING | `F005A000` | Read | One sticky bit per source. Set whether or not the source is enabled |
| ENABLE | `F005A004` | Read/write | Sources allowed to drive the IRQ line |
| ACK | `F005A008` | Write | Each 1 bit clears that PENDING bit |

The registers are 11 bits wide (mask `7FF`). Higher bits read as zero.

| Bit | Source | Kind | Rises when |
| --- | --- | --- | --- |
| 0 | Timer 0 | Edge | Timer 0 expires. The kernel's scheduling tick |
| 1 | Timer 1 | Edge | Timer 1 expires. Kernel deadlines |
| 2 | Input FIFO | Level | On every tick while the FIFO holds an event |
| 3 | Disk | Edge | The I/O adapter's STATE becomes done, data or selection timeout, or a v9 command ends |
| 4 | Mailbox | Level | Host-to-guest word waiting. Tied low on V2 |
| 5 | Sound | Edge | A PCM voice end or a volume ramp event. See [sound](sound.md) |
| 6 | Vertical blank | Edge | Every display blank, 60 Hz |
| 7 | Blitter | — | Retired. Never rises on V2 |
| 8 | List engines | Edge | An event from either DMA list |
| 9 | Frame start | Edge | A graphics list is dispatched |
| 10 | Frame published | Edge | A finished frame is shown at a blank |

Bits 9 and 10 are defined by [peripherals v14](../../spec/devices/mmio-v14.md#interrupts); bits 0–4 by [peripherals v2](../../spec/devices/mmio-v2.md#interrupt-controller). See [Interrupt controller](../decisions.md#interrupt-controller).

### Rules

- **Sticky.** A PENDING bit stays set until software writes a 1 to the same bit of ACK.
- **A new event wins.** If an event and an ACK of the same bit land on the same edge, the bit stays set, so no event is lost.
- **Level sources re-assert.** Bits 2 and 4 set themselves again on every tick while their condition holds. A handler must empty the input FIFO before it acknowledges bit 2, or the bit comes straight back.
- **The line** is `(PENDING & ENABLE) != 0`.
- **Reset** clears PENDING and ENABLE.

### How the CPU takes an interrupt

The CPU has one IRQ input and an interrupt-enable bit, IE. It tests both only at a native instruction boundary, where the next instruction would dispatch. So every native instruction either completes or never starts. In supervisor mode the CPU enters vector 6, as below. In user mode the interrupt is a user exit through vector 7 instead: the CPU saves the program's state in a trap frame, the kernel serves the interrupt, and RESUME continues the program at the pending instruction ([cpu](cpu.md#memory-protection-mmu)). See [Interrupts at native instruction boundaries](../decisions.md#interrupts-at-native-instruction-boundaries).

1. With IE and the IRQ sample both set, the CPU enters microcode vector 6 instead of dispatching.
2. Vector 6 clears IE, pushes the interrupted next-instruction address (NPC) on the return stack and SAVEs the live operand registers ([microcode format v4](../../spec/microcode/format-v4.md#interrupts-and-traps)).
3. The handler runs with interrupts off. `IRET` RESTOREs the registers, returns and sets IE again.

In the reference emulator, a source raised on edge *e* reaches the CPU on edge *e* + 1, because the host samples the line after each edge's device tick ([processor v1](../../spec/microarchitecture/processor-v1.md#interrupt-input-abi-v6)). On the board, the CSC samples the updated line on the same 32 MHz edge as the slot reply, so the CPU sees the new level with that access's completion. Block operations such as `MOVEW` run in chunks of at most 32 units, so an interrupt waits at most one chunk.

The kernel has one handler, `sched_interrupt`. It reads PENDING, serves the disk, input, Timer 0, Timer 1, vertical blank, publication, sound and list sources in turn, and may switch tasks before it returns. Kernel code that disables interrupts keeps each span short; long operations open a window at safe points so pending handlers can run.

## Timers and the scheduling tick

Two identical down-counters raise IRQ 0 and IRQ 1. Each can also be polled.

| Offset | Timer 0 | Timer 1 | Access | Meaning |
| --- | --- | --- | --- | --- |
| `0` | `F0052000` | `F0052010` | Read/write | PERIOD. A write loads the period and the count and clears the expiry bit. 0 stops the timer |
| `4` | `F0052004` | `F0052014` | Read | REMAINING count |
| `8` | `F0052008` | `F0052018` | Read/write | Sticky expiry bit. Any write clears it |

When the count reaches its last unit the timer sets its expiry bit, raises its interrupt source and reloads from PERIOD. The timer's own expiry bit and the PENDING bit are independent: clearing one does not clear the other.

**Units.** One unit is one edge of the reference machine's 16 MHz clock, 62.5 ns. The board's system slot advances the timers once every two 32 MHz CSC clocks, so a period means the same time on both. See [Timers and mailboxes](../decisions.md#timers-and-mailboxes).

**The timebase.** `RDCTX 15` and `16` read a 64-bit count of the same edges. On the board the system slot keeps it: it advances on the timer step while the guest runs, whatever the CPU is doing, and the CPU reads it over its own 64-bit link. It stops while the guest is in reset, parked, halted or faulted. In the emulator it is the CPU's clock count, which is the same edge count. So the counter and the timers never disagree ([the machine timebase](../../archive/adr/0072-machine-timebase.md)).

**The kernel's use.**

- **Timer 0** is the scheduling tick. The kernel writes a period of 160,000 units, a 10 ms tick. Each tick advances `TimeMs` by 10 and ends the running task's one-tick slice, so tasks of the same priority take turns. See [Preemptive tasks](../decisions.md#preemptive-tasks).
- **Timer 1** serves deadlines. The kernel keeps a sorted list of alarms in timebase edges (`RDCTX 15` and `16`) and arms Timer 1 for the earliest one. On the board the arming takes fewer edges than the kernel allows for, so Timer 1 can expire a few edges early; the alarm handler then re-arms for the remainder.

## Mailbox

The mailbox is a pair of one-word slots between the guest and the host. It exists only in the compatibility profiles. On V2, the emulator and the board both answer ERROR for its page, and IRQ 4 never rises. Programs that need the host use MCP and the debug view instead.

| Address | Access | Meaning |
| --- | --- | --- |
| `F0055000` | Read | Bit 0: a host-to-guest word is waiting. Bit 1: the guest-to-host slot is full |
| `F0055004` | Read | Take the host-to-guest word, or 0 when empty |
| `F0055008` | Write | Send a word to the host. Refused with Full while the slot holds one |

## Machine identity and capability probing

A few read-only registers tell software what machine it runs on. Software probes them before using a feature, because the emulator and the board can be configured differently.

| Register | Address | V2 board | Meaning |
| --- | --- | --- | --- |
| RAM_SIZE | `F005D000` | `02000000` (32 MiB) | Bytes of RAM. A whole number of MiB, 16 to 256 |
| SYSTEM_FEATURES | `F005E018` | `00000018` (24) | Feature bits, below |
| GFX_VERSION | `F005C300` | 2 | Graphics contract version |
| GFX_STATUS bit 10 | `F005C308` | 1 | The command processor checks work inline (V2) |
| SECTORS | `F005420C` | 65,536 | Size of the v9 alias's medium, always 65,536. READ CAPACITY gives each target's real size |

| SYSTEM_FEATURES bit | Meaning | V2 |
| --- | --- | --- |
| 0 | List engines can copy disk sectors to RAM | 0 |
| 1 | List engines can copy console rows | 0 |
| 2 | Timed sample batches | 0 |
| 3 | The machine has the V2 graphics device | 1 |
| 4 | The machine has the I/O adapter | 1 |

`RAM_SIZE` never changes while the machine runs. The kernel derives its memory layout from it at boot. See [RAM size is reported](../decisions.md#ram-size-is-reported).

**The probe.** `SYSTEM_FEATURES` lives in the list-engine control page, which older machines lack, so the kernel probes in this order:

1. Write ENABLE with bit 8 set and read it back. The bit sticks only on a machine with list engines.
2. If it stuck, read `SYSTEM_FEATURES` with the checked `__builtin_mmio_read32`, which returns a status instead of trapping.
3. Treat the machine as the V2 board profile only when `SYSTEM_FEATURES` is exactly 24 and GFX_STATUS bit 10 is set. `CONS32_COMPACT_PROFILE(features)` in `cons32_compact.h` performs this test. Bit 3 alone is not enough, and a program built against the old value 8 no longer finds the profile.

The graphics memory sizes (`TRAM_INPUT_SIZE` and the rest) are probed the same way; see [graphics](graphics.md).

### The kernel info block

The info block is not hardware, but it is how host tools find the machine's software layout. The kernel writes it at boot at the fixed address `00001000`, 256 bytes long, writing the magic last so that a reader that sees the magic sees a whole block.

| Offset | Field |
| --- | --- |
| 0 | Magic `C32K` |
| 4 | Version, 2 |
| 8, 12, 16 | Crash record, task table, task capacity |
| 20, 24, 28 | Symbol table, symbol count, symbol capacity |
| 32, 36 | Current task, tick count |
| 40, 44 | Page pool start (`00004000`) and end |
| 48, 52 | RAM size, shim block start (`00002000`) |
| 56 | Crash record version |
| 60, 64, 68 | Guest workspace discovery |
| 72 | Console record |

MCP and the debugger read it before anything else. See [kernel v2](../../spec/abi/kernel-v2.md#info-block).

## The I/O adapter

Storage is a SCSI-2-style host adapter on the block medium page. It serves ten disk targets, 0 to 9, through one 512-byte buffer. Software writes a target and a command descriptor block (CDB), issues the command, and moves blocks through the buffer at each handshake. Every change to a terminal or data state raises IRQ 3. The adapter exists on every machine, and `SYSTEM_FEATURES` bit 4 reports it. See [the SCSI-style I/O adapter](../../archive/adr/0074-scsi-style-io-adapter.md) and [peripherals v15](../../spec/devices/mmio-v15.md).

![The kernel writes TARGET, the CDB and ISSUE 1 to the I/O adapter at F0054210; the adapter checks the command and asks the target's medium for one block at a time, raises IRQ 3 when a block is ready, and the kernel copies the buffer and writes ISSUE 2 for the next block or ISSUE 3 to release; below, the FAT v3 layout of boot block, allocation table, root directory and data clusters](../diagrams/disk-and-fat.svg)

| Address | Register | Access | Meaning |
| --- | --- | --- | --- |
| `F0054000`–`F00541FF` | Buffer | Read/write, byte lanes | The 512 bytes of the current block or the returned data |
| `F0054210` | TARGET | Read/write | Target of the next command, 0–15 |
| `F0054214`–`F005421C` | CDB0–CDB2 | Read/write | CDB bytes 0–11, four per word, byte 0 (the opcode) in bits 7–0 of CDB0 |
| `F0054220` | ISSUE | Write | 1 starts a command, 2 continues a transfer, 3 releases the adapter |
| `F0054224` | STATE | Read | 0 idle, 1 busy, 2 done, 3 selection timeout, 4 data |
| `F0054228` | SCSI_STATUS | Read | GOOD `00`, CHECK CONDITION `02` or BUSY `08` |
| `F005422C` | RESIDUE | Read | Bytes requested but not yet moved |

### Commands

| Opcode | Command | Effect |
| --- | --- | --- |
| `00` | TEST UNIT READY | GOOD when the target is ready |
| `03` | REQUEST SENSE | 18 bytes of fixed-format sense, then clears it |
| `12` | INQUIRY | 36 bytes: a removable direct-access disk, vendor `CONS-32 `, product `DISK` |
| `25` | READ CAPACITY(10) | The last LBA and the block length 512, big-endian |
| `28` | READ(10) | Reads 1–32 blocks from a 32-bit LBA |
| `2A` | WRITE(10) | Writes 1–32 blocks to a 32-bit LBA |

The adapter decodes the CDB on the edge after ISSUE 1. A target from 10 to 15 ends in selection timeout. Otherwise a failing check ends the command with CHECK CONDITION and sets the one sense latch, which REQUEST SENSE reads back:

| Condition | Sense key | ASC |
| --- | --- | --- |
| Opcode the target does not answer | ILLEGAL REQUEST | `20` |
| LBA range past the last block | ILLEGAL REQUEST | `21` |
| More than 32 blocks | ILLEGAL REQUEST | `24` |
| No medium in the slot | NOT READY | `3A` |
| First command after a medium is mounted | UNIT ATTENTION | `28` |
| WRITE to a read-only medium | DATA PROTECT | `27` |
| Backend failure | MEDIUM ERROR | `11` on a read, `0C` on a write |

INQUIRY and REQUEST SENSE answer whether or not a medium is present, and they neither block on nor consume a pending unit attention.

### A transfer, step by step

A READ(10):

1. Write the target to TARGET and the CDB to CDB0–CDB2.
2. Write 1 to ISSUE. STATE becomes 1 (busy).
3. Wait for IRQ 3, or poll STATE. When the first block is in the buffer, STATE becomes 4 (data), or 2 (done) after the last block.
4. Copy the 512 bytes out of the buffer.
5. In data, write 2 to ISSUE for the next block and go back to step 3. After the last block, write 3 to ISSUE to release the adapter.

A WRITE(10) fills the buffer with the first block before step 2, and fills it with the next block before each ISSUE 2. ISSUE 3 in data abandons the rest of a transfer; blocks already written stay written. A backend failure ends the command with MEDIUM ERROR, and RESIDUE counts the failed block and every block after it.

**While busy** the buffer, TARGET, the CDB, ISSUE 1 and ISSUE 3 refuse with Busy (4), so a command's data cannot be disturbed. ISSUE 2 outside the data state, a TARGET above 15 and any other ISSUE value are refused with Value (3). STATE, SCSI_STATUS and RESIDUE stay readable.

**Latency** is not fixed. A block of the emulator's resident medium ends one edge after it starts. A host-served block waits for the host's reply, which on the board means the MiSTer's hard processor system (HPS) and varies widely. Software waits for STATE, never for a time.

**Reset** clears the registers and the sense and cancels a host request. It keeps every mounted medium and its pending unit attention.

### The v9 registers

The older single-sector controller stays as an alias for target 0: LBA at `F0054200`, STATUS at `F0054204` (0 idle, 1 busy, 2 complete, 3 bad LBA, 4 I/O error), COMMAND at `F0054208` (0 acknowledge, 1 read, 2 write) and SECTORS at `F005420C`, which always reads 65,536. It shares the buffer with the adapter, and each refuses with Busy while the other is busy. The kernel uses the adapter on every machine that reports it, which is every current machine ([peripherals v13](../../spec/devices/mmio-v13.md)).

### Disks and their sizes

| Machine | Targets |
| --- | --- |
| Reference emulator | Target 0 is the resident 32 MiB medium of 65,536 blocks, held in device state and loaded from `--disk FILE`. Targets 1–9 are host files given with `--disk N=FILE`, or `--disk-ro N=FILE` for a read-only medium. Each is any whole number of 512-byte blocks |
| MiSTer board | Ten image slots in the on-screen display (OSD): Boot disk `S0` is target 0, and System disk, User disk and Disk 3–9 are `SC1`–`SC9`. Every slot is host-served, so target 0 is empty until an image is mounted in `S0`. The HPS moves each block over `hps_io` |

The adapter takes a medium of up to 2^32 − 1 blocks on the board and 2^32 in the C model, so the adapter itself no longer limits a disk to 32 MiB. The file system still does: the kernel mounts a FAT v3 volume only when its boot block's total equals the medium's size and is at most 65,536 sectors (below). A larger image mounts in its slot and answers raw block commands, but the kernel refuses its file system.

On the board a slot changes at once when the menu mounts an image, even in the middle of a transfer, and latches a unit attention. A block step underway on that slot ends with MEDIUM ERROR. A block past the end of the image or a write to a read-only image also ends with MEDIUM ERROR. INQUIRY, REQUEST SENSE and READ CAPACITY write their data one word per edge, so STATE stays busy for up to nine edges longer than in the model. The disk LED shows activity.

### The kernel's driver

The task making a file call owns the adapter while it holds the disk lock; there is no separate file-system task. A command runs from the idle state, waits for each state change on IRQ 3 so other tasks run, moves each block through the buffer, with `MOVEW` where it can, and releases the adapter before the lock goes. On the full reference machine, whose sequencer has a privileged system disk channel, the kernel moves multi-block transfers with a system COPY instead. The V2 machine has no such channel, so the CPU moves every block there.

At boot the kernel reads the capacity of every target. Target 1 is the root volume when it answers, and target 0 otherwise. Every other ready target appears as a directory in the root: `BOOT` for target 0, `HOME` for target 2 and `DISK3` to `DISK9` for the rest. Before using a volume the kernel sends TEST UNIT READY, and when it sees a unit attention it rereads the capacity and remounts that volume ([kernel v20](../../spec/abi/kernel-v20.md)). Raw block access is `DiskRead`.

## FAT v3

The file system is FAT-simple version 3, a small FAT-like format with one-sector clusters and 16-bit table entries. Each disk target carries one volume. Its geometry is recorded in the boot block, and readers check it against the medium before use. Because table entries are 16 bits, a volume holds at most 65,536 sectors, 32 MiB, and the kernel refuses a larger total. A smaller volume is valid when its geometry fits. See [FAT-simple file system](../decisions.md#fat-simple-file-system) and the full contract in [FAT v3](../../spec/disk/fat-v3.md).

The layout of a full-size volume, which `cons32-disk format` writes:

| Sectors | Count | Use |
| --- | ---: | --- |
| 0 | 1 | Boot block |
| 1–256 | 256 | Allocation table: 65,536 entries of 16 bits |
| 257–288 | 32 | Root directory: 256 entries of 64 bytes |
| 289–65,533 | 65,245 | Data clusters |
| 65,534–65,535 | 2 | Unused: no table entry can name them |

**Boot block.** Bytes 0–3 hold the magic `C32F`. Little-endian words follow: version 3 at offset 4, total sectors 65,536 at 8, table start 1 and size 256 at 12 and 16, root start 257 and size 32 at 20 and 24, data start 289 at 28, and the change counter at 32. Bytes 36–511 are reserved.

**Allocation table.** Cluster *n* is sector *n*, and its entry is at byte `512 + 2n` of the image. `0000` is free, `FFFF` ends a chain and `FFFE` is reserved. The last usable cluster is `FFFD`. The kernel keeps the whole table in RAM.

**Directories.** Each 64-byte entry holds a name of up to 40 bytes, attributes, first cluster, size and a change stamp. The root is fixed at 256 entries. A subdirectory is a chain of clusters holding entries of the same form, starting with `.` and `..`, and grows one cluster at a time.

**Checks.** On mount the kernel compares each geometry field with the medium's size and refuses a mismatch with error −8, naming the field (for example `disk: not mounted, error -8: total sectors`). It accepts only version 3. A chain that reaches a free or reserved entry, leaves the data clusters or runs too long is corrupt.

**Two implementations.** The host tool `cons32-disk` (in `toolchain/disk/`) builds and edits images, and `kernel/fat.c` implements the same format on the machine. Both must produce byte-identical images, stamps and counter included, for the same operations. `cons32-disk IMAGE upgrade` converts v1 and v2 images; `fsck` checks an image on the machine.

## Input

All input reaches the guest as 32-bit event words in one first-in, first-out queue (FIFO) of 32 entries. The top byte names the event type.

| Register | Address | Access | Meaning |
| --- | --- | --- | --- |
| COUNT | `F0051000` | Read | Events queued, 0–32 |
| POP | `F0051004` | Read | Remove and return the oldest event, or 0 when empty |
| DROPPED | `F0051008` | Read | Saturating count of events lost to a full queue |

Read COUNT to tell a queued zero word from an empty queue. Writes are refused with Direction. IRQ 2 stays pending while COUNT is above zero.

| Type | Event | Low 24 bits |
| --- | --- | --- |
| 1 | Key | Scancode in bits 15:0, pressed in bit 16 |
| 2 | Pointer position | X in bits 9:0, Y in bits 19:10, absolute screen coordinates |
| 3 | Pointer button | Button in bits 7:0, pressed in bit 16 |
| 4 | Controller button | Button in bits 7:0, pressed in bit 16, slot in bits 23:20 |
| 5 | Controller axis | Signed 16-bit value in bits 15:0, axis in bits 19:16, slot in bits 23:20 |
| 6 | Controller presence | Attached in bit 0, slot in bits 23:20 |
| 7 | Character | Unicode code point in bits 20:0 |

**Scancodes** are SDL scancodes, which are the USB HID keyboard usage numbers: A is 4, F1 is 58, left Ctrl is 224. **Characters** are separate type 7 events that follow the key event. A program that reads text reads only type 7. Return, Backspace and Ctrl+C also produce characters U+000A, U+0008 and U+0003. Mapping a code point to a CP437 cell for display is the guest's job. **Pointer buttons** are 1 left, 2 middle and 3 right; a wheel step is a press and release of button 6 (up) or 7 (down). On V2 the pointer position is clamped to 639 × 479. The formats are in [peripherals v1](../../spec/devices/mmio-v1.md#input-fifo) and [v2](../../spec/devices/mmio-v2.md#character-input-events).

### Where events come from

| Host | Source |
| --- | --- |
| SDL desktop | Key events from SDL scancodes, characters from SDL text input, mouse motion, buttons and wheel, game controllers |
| MCP | `console_type` queues the code points of a string as type 7 events; raw event words can be queued too |
| MiSTer board | The HPS forwards keyboard and mouse as PS/2-style packets, and joystick states, through `hps_io` |

On the board three adapters turn HPS input into event words, with priority keyboard, then mouse, then controllers:

- **Keyboard.** Translates PS/2 set-2 make and break codes to the same SDL scancodes, and generates US-layout character events, tracking Shift, Caps Lock and Num Lock. Ctrl+C gives U+0003; Alt suppresses characters.
- **Mouse.** Integrates PS/2 relative movement into an absolute position clamped to 640 × 480, and reports button changes as type 3 events. There is no wheel.
- **Controllers.** Four fixed slots report button changes, stick and trigger axes and presence.

### The kernel's routing

The input interrupt drains the FIFO into the queue of the console being shown, within a time budget per interrupt. Pointer events go only to a console that opted in with `ConPointer`. Before any queue, the kernel takes the console keys: Ctrl+Alt+F1 to F9 show text consoles, and Ctrl+Alt+F12 returns to the GUI. Programs read with `GetChar`, `GetEvent` and `KeyAvail` ([kernel v5](../../spec/abi/kernel-v5.md#console-input)). See [Virtual consoles are the only console model](../decisions.md#virtual-consoles-are-the-only-console-model-owner).

## Startup text console

The startup console is an 80 × 30 grid of 8 × 16 character cells that the hardware draws without the CPU. Each cell is two bytes in text RAM at `F0057000 + 2 × (80y + x)`: a CP437 character and an attribute byte. MODE at `F0056000` selects the console (nonzero) or graphics (0). CURSOR at `F0056004` holds x in bits 7:0 and y in bits 15:8, and CURSOR_STYLE at `F0056008` holds visibility, blink and the scanline range.

On V2 the console is white on black from a private built-in font. Attributes, cursor and style are stored and read back but not drawn, there is no text over graphics, and reads of the old font window `F0059000`–`F0059FFF` are refused with Direction. Programs that draw a raster use the software font. See [Startup text console](../decisions.md#startup-text-console) and [the V2 contract](../../spec/devices/mister-compact-v2.md#display).

## Planned

No change to the system devices is approved. The hardware specification freezes once the SDRAM problem is solved ([Clock and approved CPU upgrades](../decisions.md#clock-and-approved-cpu-upgrades-owner)).

## Where it lives

| What | Path |
| --- | --- |
| Device contracts | [spec/devices/mmio-v1.md](../../spec/devices/mmio-v1.md) to [mmio-v13.md](../../spec/devices/mmio-v13.md) (each version amends the last), [mmio-v14.md](../../spec/devices/mmio-v14.md), [mmio-v15.md](../../spec/devices/mmio-v15.md) (the I/O adapter) |
| V2 board contract | [spec/devices/mister-compact-v2.md](../../spec/devices/mister-compact-v2.md) |
| Bus map and refusals | [spec/bus/memory-v9.md](../../spec/bus/memory-v9.md), [spec/bus/memory-v6.md](../../spec/bus/memory-v6.md) |
| Interrupt entry | [spec/microarchitecture/processor-v1.md](../../spec/microarchitecture/processor-v1.md), [spec/microcode/format-v4.md](../../spec/microcode/format-v4.md) |
| File system | [spec/disk/fat-v3.md](../../spec/disk/fat-v3.md) |
| C model | [hardware/devices/bus.c](../../hardware/devices/bus.c), [irq.c](../../hardware/devices/irq.c), [devices.c](../../hardware/devices/devices.c), [disk.c](../../hardware/devices/disk.c), [disk_media.c](../../hardware/devices/disk_media.c), [adapter.c](../../hardware/devices/adapter.c), [adapter_command.c](../../hardware/devices/adapter_command.c), [adapter_media.c](../../hardware/devices/adapter_media.c), [ram_size.c](../../hardware/devices/ram_size.c), [text.c](../../hardware/devices/text.c), [hardware/include/cons32_devices.h](../../hardware/include/cons32_devices.h) |
| Board RTL | [fpga/io/compact/cons32_csc_system.sv](../../fpga/io/compact/cons32_csc_system.sv), [cons32_irq.sv](../../fpga/io/compact/cons32_irq.sv), [fpga/io/cons32_timer.sv](../../fpga/io/cons32_timer.sv), [cons32_disk.sv](../../fpga/io/cons32_disk.sv), [cons32_adapter.sv](../../fpga/io/cons32_adapter.sv), [cons32_adapter_decode.sv](../../fpga/io/cons32_adapter_decode.sv), [cons32_disk_host.sv](../../fpga/io/cons32_disk_host.sv), [cons32_disk_slots.sv](../../fpga/io/cons32_disk_slots.sv), [cons32_sector_buffer.sv](../../fpga/io/cons32_sector_buffer.sv), [cons32_input_fifo.sv](../../fpga/io/cons32_input_fifo.sv), [cons32_keyboard.sv](../../fpga/io/cons32_keyboard.sv), [cons32_mouse.sv](../../fpga/io/cons32_mouse.sv), [cons32_gamepads.sv](../../fpga/io/cons32_gamepads.sv) |
| Board wiring and decode | [fpga/mister/compact/emu.sv](../../fpga/mister/compact/emu.sv), [fpga/mister/csc-map.md](../../fpga/mister/csc-map.md) |
| Host | [simulator/machine/devices.odin](../../simulator/machine/devices.odin), [disk_session.odin](../../simulator/machine/disk_session.odin), [disk_file.odin](../../simulator/machine/disk_file.odin), [disk_slots.odin](../../simulator/machine/disk_slots.odin), [simulator/desktop/input.odin](../../simulator/desktop/input.odin), [mcp/console.odin](../../mcp/console.odin) |
| Kernel | [kernel/sched.c](../../kernel/sched.c), [kernel/timing/timer.c](../../kernel/timing/timer.c), [kernel/disk.c](../../kernel/disk.c), [kernel/scsi.c](../../kernel/scsi.c), [kernel/volume.c](../../kernel/volume.c), [kernel/fat.c](../../kernel/fat.c), [kernel/geometry.c](../../kernel/geometry.c), [kernel/input.c](../../kernel/input.c), [kernel/input_drain.c](../../kernel/input_drain.c), [kernel/info.c](../../kernel/info.c), [kernel/trap_guard.c](../../kernel/trap_guard.c), [kernel/gfx_device.c](../../kernel/gfx_device.c) |
| Guest headers | [compiler/runtime/include/cons32.h](../../compiler/runtime/include/cons32.h), [cons32_compact.h](../../compiler/runtime/include/cons32_compact.h) |
| Disk tool | [toolchain/disk/](../../toolchain/disk/) |
| Tests | [tests/components/test_devices.c](../../tests/components/test_devices.c), [test_devices_disk.c](../../tests/components/test_devices_disk.c), [test_devices_adapter.c](../../tests/components/test_devices_adapter.c), [kernel/test/scsi_test.c](../../kernel/test/scsi_test.c), [tests/integration/kernel/volumes.sh](../../tests/integration/kernel/volumes.sh), [fpga/test/adapter_test.sv](../../fpga/test/adapter_test.sv), [cpu_irq_test.c](../../tests/components/cpu_irq_test.c), [cpu_device_refusal_test.c](../../tests/components/cpu_device_refusal_test.c), [kernel/test/fat_test.c](../../kernel/test/fat_test.c), [toolchain/disk/fat_test.odin](../../toolchain/disk/fat_test.odin), [tests/integration/disk.sh](../../tests/integration/disk.sh), [tests/integration/disk_irq/](../../tests/integration/disk_irq/), [simulator/desktop/input_test.odin](../../simulator/desktop/input_test.odin), [fpga/test/io_test.sv](../../fpga/test/io_test.sv), [fpga/test/input_adapters_test.sv](../../fpga/test/input_adapters_test.sv) |
