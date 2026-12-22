<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Machine snapshot format v21

The header is `43 33 32 53 15 00 00 00`. Format v21 is [format v20](format-v20.md) with one
change: the device payload ends with the adapter part, which holds the state of the
[peripherals v15](../devices/mmio-v15.md) I/O adapter. The header, RAM size, configuration and
CPU block v9 are the same as in v20, and the file is `CONS32_ADAPTER_BYTES` (1,280) bytes longer
than the v20 file of the same machine.

A machine without the [protected profile](../microarchitecture/protected-profile-v1.md) writes
v21. A machine with the profile writes [format v22](format-v22.md), which keeps this payload and
extends the CPU block. The MiSTer cores take no snapshots.

## Adapter part

The adapter part starts at `CONS32_ADAPTER_OFFSET` on a V1 machine and right after VRAM on a V2
machine ([C/Odin ABI v23](../abi/c-odin-v23.md#device-state)). It is 64 little-endian 32-bit
words followed by 1,024 bytes reserved for the data link. Words 27–63 and the reserved bytes are
zero.

| Word | Meaning |
| --- | --- |
| 0 | TARGET, 0–15 |
| 1–3 | CDB0–CDB2 |
| 4 | STATE: 0 idle, 1 busy, 2 done, 3 selection timeout, 4 data |
| 5 | SCSI_STATUS: `00` GOOD, `02` CHECK CONDITION or `08` BUSY |
| 6 | RESIDUE |
| 7 | Sense latch: key in bits 3–0, ASC in 15–8, ASCQ in 23–16, target in 27–24, bit 31 valid |
| 8 | Phase of the command: 0 none, 1 command, 2 read, 3 write |
| 9 | Active target, 0–15 |
| 10 | Next LBA of a transfer |
| 11 | Blocks left in a transfer, 1–32 |
| 12 | Tag of the outstanding host request |
| 13 | 1 when the host's last reply reported an error |
| 14 | UNIT ATTENTION pending, one bit per slot |
| 15 | Read-only, one bit per slot |
| 16 | Host-mounted, one bit per slot |
| 17–26 | Capacity in blocks of slots 0–9, 0 for an empty slot |

The slot bitmaps use bits 0–9. Host media hold no data in the snapshot: the host reopens its own
images. A slot the host never mounted holds target 0's resident medium or nothing.

## Validation

A reader rejects a file whose adapter part:
- sets a reserved word, a reserved byte or a slot bit above 9;
- marks a slot read-only or attention without marking it host-mounted, or flags an empty slot;
- gives a capacity to a slot the host did not mount;
- holds a TARGET or active target above 15, a STATE above 4, another SCSI_STATUS, or a sense
  word with reserved bits set, or a nonzero sense without bit 31;
- holds a phase that does not fit STATE: idle, done and timeout need phase 0 and no pending
  host request; busy and data need a transfer whose remaining 1–32 blocks lie on the active
  target's medium.

## Compatibility

The simulator reads v19–v22, and on a V1 machine also v12–v18. A file older than v21 gains an
all-zero adapter part, an idle adapter with target 0's resident medium and empty slots. The
reader never rewrites such a file.
