<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Machine snapshot format v20

The header is `43 33 32 53 14 00 00 00`. File offsets, lengths, little-endian
encoding, graphics configuration and device payloads follow
[format v19](format-v19.md). Full-machine snapshots remain limited to graphics
profiles with a serializable device payload. The compact MiSTer graphics profile
does not support full-machine snapshots.

## CPU block v9

The block begins at byte 32 and contains 6,024 unsigned 64-bit words. The table
lists changes from [CPU block v8](format-v19.md#cpu-block-v8). Word indices start
at zero.

| Word | Meaning |
| --- | --- |
| 22 | DSP, the explicit RAM frame pointer, independent of register depth |
| 24, 25 | Zero. Native microcode tracks the software bounds in A14 and A15. |
| 28 | Live operand count, 0 through 64, readable through CTX 20 |
| 29, 30 | Zero. No automatic operand write-back is pending. |
| 64–127 | Live 32-bit registers in TOS-first order followed by zeroes |
| 6018 | Operand ABI, exactly 4 for the private register file |
| 6019–6023 | Reserved, zero |

A reader validates the control store and current instruction under C32U v4.
Fixed operand indices reach 63. CTX 20 is read-only. Bus transactions may
include explicit stores and loads during SAVE, RESTORE and interrupt handling.
Automatic stack fills and spills are invalid. The reader reconstructs the ring
from its live words without storing a physical head index.

## Compatibility

The simulator resumes v20 with native ABI 7. Accepted v12–v19 files resume
under the previous stack rules, with zero in word 6018 wherever present. Saving
a legacy machine writes v19. The loader rejects a header and CPU marker that
disagree before changing the machine. A version change alone cannot convert
a RAM-backed stack, its microcode or its native image to private registers.
