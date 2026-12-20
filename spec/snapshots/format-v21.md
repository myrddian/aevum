<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Machine snapshot format v21

The header is `43 33 32 53 15 00 00 00`. Format v21 adds the state of the I/O adapter of
[peripherals v15](../devices/mmio-v15.md) to the device payload, and lets one header serve both
stack models. Everything else follows [format v20](format-v20.md) and
[format v19](format-v19.md).

## CPU block

The block is CPU block v9 of [format v20](format-v20.md#cpu-block-v9) with one change: word 6018,
the operand ABI, is 0 for a machine under the RAM-backed stack rules of
[format v19](format-v19.md#cpu-block-v8) and 4 for the private register file. Any other value is
refused. The reader applies the rules of the stack model the word names.

## Device payload

The payload of v19 and v20 for the same selection comes first, byte for byte. The adapter part,
1,280 bytes, follows it:

| G | Adapter part at | D | Total at 16 MiB RAM |
| --- | ---: | ---: | ---: |
| 1 | 40,294,272 | 40,295,552 | 57,252,064 |
| 2 | 36,170,624 + I + M + 2 × O + V | 36,171,904 + I + M + 2 × O + V | 70,053,088 at the minimum sizes |

At the guaranteed minimum V2 sizes D is 53,096,576.

General register words 30 and 31, zero in v19 and v20, are the adapter's countdown and its host
request:

| Word | Meaning |
| --- | --- |
| 30 | WAIT, the edges until the adapter's next step, 0 to 2. Zero while it waits for nothing |
| 31 | REQUEST, the block request posted to the host: 0 none, 1 read, 2 write |

## Adapter part

The part holds 64 words, then 1,024 reserved bytes for the data link's queues. Words 27 to 63
and the reserved bytes are zero.

| Word | Name | Meaning |
| --- | --- | --- |
| 0 | TARGET | The register, 0 to 15 |
| 1–3 | CDB0–CDB2 | The registers |
| 4 | STATE | 0 idle, 1 busy, 2 done, 3 timeout, 4 data |
| 5 | SCSI_STATUS | `00`, `02` or `08` |
| 6 | RESIDUE | The register |
| 7 | SENSE | Bit 31 set when latched; bits 27–24 its target, 23–16 ASCQ, 15–8 ASC, 3–0 the key. Bits 30–28 and 7–4 zero. All zero when clear |
| 8 | PHASE | 0 none, 1 command, 2 read, 3 write |
| 9 | ACTIVE | The target of the current command, 0 to 15 |
| 10 | LBA | The block of the current step |
| 11 | BLOCKS | The blocks left, the current one included, 1 to 32 during a transfer |
| 12 | TAG | The tag of the last host request, never 0 once one has been posted |
| 13 | REPLY_ERROR | 1 when the host failed the current block, else 0 |
| 14 | ATTENTION | Bit n set while slot n has a unit attention pending |
| 15 | READ_ONLY | Bit n set when slot n's medium is read-only |
| 16 | EXTERNAL | Bit n set when the host serves slot n |
| 17–26 | SECTORS | Word 17 + n is the block count of slot n's host medium, 0 when there is none |

The slot media themselves are not in the file: target 0's resident medium stays in the payload as
before, and a host medium stays with the host, which mounts it again before or after restore
(ADR 0074). A file restored on a host that has not mounted the same media sees medium errors or
NOT READY from those slots, never invalid state.

## Restore

Restore applies the rules of format v20 and then these:

- Bits 10 to 31 of ATTENTION, READ_ONLY and EXTERNAL are zero. A slot with READ_ONLY or ATTENTION
  set has EXTERNAL set and a nonzero SECTORS; a slot without EXTERNAL has SECTORS zero.
- TARGET and ACTIVE are below 16, STATE below 5, REPLY_ERROR below 2, REQUEST below 3.
- STATE idle, done or timeout has PHASE none, WAIT, REQUEST and REPLY_ERROR zero.
- STATE busy with PHASE command has WAIT 1 or 2, REQUEST and REPLY_ERROR zero.
- STATE busy or data with PHASE read or write has BLOCKS from 1 to 32 and LBA + BLOCKS within the
  capacity of ACTIVE. In data WAIT, REQUEST and REPLY_ERROR are zero. In busy on the resident
  medium WAIT is 1 or 2 and REQUEST zero; on a host slot either REQUEST matches the phase with
  WAIT zero and TAG nonzero, or REQUEST is zero and WAIT is 1.
- On the compact MiSTer profile, which has no adapter, STATE is idle, WAIT, REQUEST and EXTERNAL
  zero.

## Compatibility

Every machine saves v21, whatever its stack model. A v16 to v20 file is read with an adapter part
of zeroes appended: an idle adapter with no host media. Files older than v16 convert as before
and gain the same zero part. A v19 or v20 header on a file with the adapter part is refused for
its length.
