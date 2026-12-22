<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# ÆVUM peripherals v15: the I/O adapter

**Status:** Implemented, except for the later steps named here. It specifies the device side of
[ADR 0074](../../archive/adr/0074-scsi-style-io-adapter.md). The C model implements the adapter with
disk targets 0–9, and the RTL of both MiSTer cores implements it with the ten disk slots of the
MiSTer menu ([The RTL](#the-rtl)). The data link on target 15 and multi-block transfers through
the COPY channel are later steps of the ADR's migration. Items marked *ruling* were decided by
the writer and are listed under [Rulings](#rulings).

Peripherals v15 adds a SCSI-2-style host adapter to the block medium page. Every device of
[v14](mmio-v14.md) and [v13](mmio-v13.md) keeps its contract, and the v9 block medium registers
at `F0054200–F005420C` stay as an alias for target 0 ([Compatibility](#the-v9-alias)).

All words are unsigned 32-bit little-endian unless stated otherwise. Offsets are hexadecimal.
"The tick" is the device tick of an edge, which runs after that edge's bus transaction, as in
every earlier version.

## Presence

The adapter exists on every machine: the reference machines, Graphics V1 and V2, the compact
MiSTer profile and the full MiSTer machine. SYSTEM_FEATURES ([peripherals v12 system](mmio-v12-system.md))
bit 4 is 1 when it exists (*ruling R1*), so the compact profile reads 24 where it read 8, and the
full MiSTer machine 19 where it read 3. The compact profile test (`AEVUM_COMPACT_PROFILE`)
requires exactly 24, and a program built against the old value 8 no longer finds the compact
profile (*ruling R7*).

## Registers

| Address | Name | Access | Meaning |
| --- | --- | --- | --- |
| `F0054000–F00541FF` | Buffer | read, write | The existing 512-byte window, shared with the v9 registers |
| `F0054210` | TARGET | read, write | ID 0–15 of the next command. Reset value 0 |
| `F0054214` | CDB0 | read, write | CDB bytes 0–3. Byte n of the CDB is bits 8(n mod 4)+7 to 8(n mod 4) of word n div 4, so bits 7–0 of CDB0 hold the opcode |
| `F0054218` | CDB1 | read, write | CDB bytes 4–7 |
| `F005421C` | CDB2 | read, write | CDB bytes 8–11 |
| `F0054220` | ISSUE | write | 1 starts a command, 2 continues a transfer, 3 releases the adapter |
| `F0054224` | STATE | read | 0 idle, 1 busy, 2 done, 3 selection timeout, 4 data |
| `F0054228` | SCSI_STATUS | read | The status byte of the last command: GOOD `00`, CHECK CONDITION `02` or BUSY `08` |
| `F005422C` | RESIDUE | read | Bytes requested but not transferred by the last or current command |

Every register is a full word. In the [refusal table of v7](mmio-v7.md):

| Rejection | Reason |
| --- | --- |
| A proper partial lane mask on any register | Width |
| An ISSUE read, or a STATE, SCSI_STATUS or RESIDUE write | Direction |
| A TARGET value above 15, or an ISSUE value other than 1, 2 or 3 | Value |
| ISSUE 2 while STATE is not data, busy included | Value |
| A TARGET or CDB write, or ISSUE 1, while STATE is busy or data | Busy |
| ISSUE 3 while STATE is busy | Busy |
| ISSUE 1 while the v9 controller is busy or a system disk copy claims the buffer | Busy |
| A buffer access while STATE is busy | Busy |

The legacy profile observes ERROR on every refusal. The words from `F0054230` to `F0054FFF` are
holes and answer ERROR.

## Commands

ISSUE 1 latches TARGET as the command's target and sets STATE busy and RESIDUE 0. The CDB words
must not change until the command ends, and the refusals above enforce that. The adapter decodes
the CDB on the tick of the following edge, the *command tick*.

**Selection.** Targets 0–9 are disk slots and always answer. Targets 10–15 do not exist, and the
command tick sets STATE to selection timeout, with SCSI_STATUS and the sense unchanged.

**Order of checks.** On the command tick the adapter checks, in this order, and the first failing
check ends the command with CHECK CONDITION:

1. The opcode is one the target's device type answers. Otherwise ILLEGAL REQUEST, ASC `20`.
2. INQUIRY and REQUEST SENSE run now and skip the remaining checks.
3. A pending unit attention: UNIT ATTENTION, ASC `28`. The attention is consumed.
4. A medium is present. Otherwise NOT READY, ASC `3A`.
5. TEST UNIT READY and READ CAPACITY run now.
6. READ and WRITE: a transfer length above 32 gives ILLEGAL REQUEST, ASC `24`. A length of 0
   ends GOOD. An LBA range that passes the last block gives ILLEGAL REQUEST, ASC `21`. A WRITE to
   a read-only medium gives DATA PROTECT, ASC `27`.

The adapter ignores reserved CDB bits, the LUN field, the control byte and every field below that
it does not name (*ruling R2*). It checks nothing else. The driver builds correct CDBs.

| Opcode | Command | Targets | Effect |
| --- | --- | --- | --- |
| `00` | TEST UNIT READY | All | GOOD when the checks pass |
| `03` | REQUEST SENSE | All | Returns the sense, then clears it. Allocation length in CDB byte 4 |
| `12` | INQUIRY | All | Returns 36 bytes of standard data. Allocation length in CDB byte 4 |
| `25` | READ CAPACITY(10) | Disk | Returns the last LBA and the block length 512, 8 bytes, big-endian |
| `28` | READ(10) | Disk | Reads blocks. LBA in CDB bytes 2–5, length in bytes 7–8, both big-endian |
| `2A` | WRITE(10) | Disk | Writes blocks. Fields as READ(10) |

**Returned data.** A command that returns data writes the first min(allocation length, size)
bytes of its data into the buffer from offset 0 and leaves the rest of the buffer unchanged.
RESIDUE is the allocation length minus the bytes written, or 0 when the allocation is smaller.
READ CAPACITY has no allocation length and writes 8 bytes. Multi-byte fields of returned data are
big-endian, as in SCSI.

INQUIRY data: byte 0 is the device type, `00` for a disk slot. Byte 1 is `80`, removable, since a
slot's image may change under a running machine. Byte 2 is `02`, SCSI-2. Byte 3 is `02`, the
response data format. Byte 4 is 31, the additional length. Bytes 5–7 are zero. Bytes 8–15 hold
the vendor `AEVUM` padded to eight bytes, bytes 16–31 the product `DISK` padded with spaces, and bytes 32–35 the
revision `0015`. INQUIRY answers whether or not a medium is present, and a pending unit attention
neither blocks nor clears.

**Sense.** The adapter holds one sense latch: a sense key, ASC, ASCQ and the target it belongs
to. Every CHECK CONDITION sets it. REQUEST SENSE to the latch's target returns it and clears it.
REQUEST SENSE to another target returns a pending unit attention of that target, consuming it, or
otherwise NO SENSE. It ends GOOD. The 18 bytes of fixed-format sense hold `70` in byte 0, the
sense key in bits 3–0 of byte 2, 10 in byte 7, the ASC in byte 12 and the ASCQ in byte 13, and
zero elsewhere. Every ASCQ of this version is zero.

| Condition | Sense key | ASC |
| --- | --- | --- |
| Opcode the target does not answer | ILLEGAL REQUEST (`5`) | `20` |
| LBA range past the last block | ILLEGAL REQUEST | `21` |
| Transfer length above 32 blocks | ILLEGAL REQUEST | `24` |
| No medium in a disk slot | NOT READY (`2`) | `3A` |
| First command after a medium is mounted | UNIT ATTENTION (`6`) | `28` |
| WRITE to a read-only medium | DATA PROTECT (`7`) | `27` |
| Backend failure | MEDIUM ERROR (`3`) | `11` on a read, `0C` on a write |

## Transfers

READ(10) and WRITE(10) move up to 32 blocks of 512 bytes through the one buffer, a block at a
time, from the CDB's LBA upwards. RESIDUE holds 512 times the blocks not yet moved.

- **READ.** Each block step reads the next block into the buffer. After the last block STATE
  becomes done with GOOD and the buffer holds that block. After an earlier block STATE becomes
  data.
- **WRITE.** Each block step writes the buffer to the next block. The command tick takes the
  first block from the buffer as it is. After the last block STATE becomes done with GOOD. After
  an earlier block STATE becomes data, and the buffer is free for the next block.
- **Data.** Software moves one block, out of the buffer for READ or into it for WRITE, and writes
  ISSUE 2. STATE becomes busy and the next block step starts on that edge's tick. The system
  COPY channel drives this handshake for a whole command when available.
- **Release.** ISSUE 3 in data abandons the rest of the transfer. Blocks already written stay
  written. In every state but busy, ISSUE 3 sets STATE idle and changes nothing else.
- **Failure.** A backend failure ends the command with CHECK CONDITION and MEDIUM ERROR. RESIDUE
  counts the failed block and every block after it. The buffer holds what it held before the
  failed step.

## Timing and interrupts

The command tick is the tick of the edge after ISSUE 1, so a command that moves no block ends
there. A block step of a disk served from the machine's resident medium, target 0 by default,
ends on the tick of the edge after it starts. A block step of a host-served disk posts a request
to the host and waits for its reply with no fixed latency, as the asynchronous medium of
[v13](mmio-v13.md) does. It ends on the tick of the edge after the reply.

Every change of STATE to done, selection timeout or data latches IRQ source 3, as the v9
controller does. ISSUE 2 and ISSUE 3 latch nothing. Acknowledging the interrupt leaves STATE
unchanged.

## Media

Each disk slot holds no medium or one medium of 1 to 2^32 blocks, and a read-only flag. Target 0
holds the resident medium of 65,536 blocks, writable, until the host mounts another medium in it.
The host mounts and ejects media between edges, never while STATE is busy or data. A mount
latches a unit attention on its target. An eject leaves the slot empty. Reset preserves every
slot and its pending attention, as it preserves the medium.

## System disk COPY

On a sequencer with the privileged disk channel, bit 31 of SYSTEM_TARGET selects the adapter.
Bit 30 requests a write. Bits 29–20 are zero, bits 19–16 select target 0–9 and bits 15–0
are the starting LBA. DATA_BASE is word aligned and DATA_BYTES is 1–32 whole sectors.
The list and descriptor windows are empty. Only the kernel may delegate this operation.
The channel issues one READ(10) or WRITE(10) and copies words through the existing sector
window, staging the first write before ISSUE 1. It acknowledges intermediate blocks with
ISSUE 2 and waits for the terminal status before releasing the buffer. A failed transfer
can have changed earlier blocks. Software must check the result before using the data.
With bit 31 clear the legacy one-sector system read is unchanged.

The compact sequencer has no privileged system disk channel. The kernel uses the adapter's
ordinary 512-byte window there and when a channel is unavailable. The CPU moves one block
at each handshake, including within a multi-block command.

## The v9 alias

The v9 registers address target 0's resident medium, with their own status, as in v9 and v13.
The adapter and the v9 controller share the buffer and exclude each other: a v9 LBA or legal
COMMAND write is refused Busy while STATE is busy or data, and ISSUE 1 is refused while the v9
status is busy. SECTORS still reads 65,536. The kernel's file system and program loader use the
adapter wherever SYSTEM_FEATURES reports it, which is every machine now, and the v9 registers
only on a machine without the register. The v9 alias remains available for compatibility
pending the owner's removal decision.

## The RTL

Both MiSTer cores implement the adapter in `fpga/io/aevum_disk.sv` and its parts, with the
registers, refusals, checks and sense above, and differ from the C model only as follows.

- **Slots.** Targets 0–9 are the ten image slots of the MiSTer menu, `S0` to `S9`, and every
  one is host-served: there is no resident medium, so target 0, and the v9 registers with it,
  hold no medium until the menu mounts an image in `S0` (*ruling R8*). A slot holds the image's
  size in whole blocks, at most 2^32 − 1, and MiSTer's read-only flag.
- **Mounts.** The menu mounts at any time, also while STATE is busy or data. The slot changes at
  once and latches its unit attention. A block step of that slot that is underway ends in MEDIUM
  ERROR. One that starts later sees the new medium, and ends in MEDIUM ERROR when its block lies
  beyond it or a WRITE meets a read-only image (*ruling R9*).
- **Returned data.** INQUIRY, REQUEST SENSE and READ CAPACITY(10) decide on the command tick, as
  above, and then write their returned words into the buffer one word per edge. STATE stays busy
  until the tick of the edge that writes the last word, up to nine edges after the command tick,
  and becomes done there with its interrupt (*ruling R10*). A command that returns no data ends
  on the command tick.
- **Snapshots.** The MiSTer cores take no snapshots, so the RTL holds no snapshot state.

## Reset and device state

Reset sets TARGET, the CDB words, STATE, SCSI_STATUS, RESIDUE and the sense to zero and cancels a
host request. It preserves the slots. The adapter adds the
[device payload part of format v21](../snapshots/format-v21.md#adapter-part) to snapshots.

## Rulings

| Ruling | Decision |
| --- | --- |
| R1 | SYSTEM_FEATURES bit 4 reports the adapter, so a kernel can use it where it exists and the v9 registers elsewhere |
| R2 | The adapter ignores EVPD, RelAdr, PMI, FUA and DPO. It answers only what ADR 0074's table names |
| R3 | The transfer handshake is STATE data and ISSUE 2, and ISSUE 3 releases the adapter. ADR 0074 leaves the pacing of blocks between the adapter and the copy open |
| R4 | One sense latch serves all targets, tagged with its target |
| R5 | Commands decode on the command tick, one edge after ISSUE, so ISSUE itself only latches |
| R6 | The INQUIRY revision is `0015`, for peripherals v15 |
| R7 | The compact profile reports the adapter in SYSTEM_FEATURES bit 4 like every machine, and its profile test moves from exactly 8 to exactly 24 rather than masking, which keeps kernel code layout unchanged. Programs built against 8 must be rebuilt |
| R8 | Every MiSTer slot is host-served, so the cores keep no resident medium for target 0 |
| R9 | A MiSTer mount is never held back. A transfer that it overtakes fails as a backend failure instead of reading the old medium |
| R10 | The RTL writes returned data at one word per edge and stays busy until the last word, which software sees only as more polls of STATE |

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
