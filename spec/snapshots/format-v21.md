<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Machine snapshot format v21

The header is `43 33 32 53 15 00 00 00`. Format v21 is [format v20](format-v20.md) with
CPU block v10. Only a machine with the [protected profile](../microarchitecture/protected-profile-v1.md)
writes it. Other machines still write v20, or v19 for a legacy machine. The file is 512 bytes
longer than the v20 file of the same machine. RAM, ROM and the device payload follow the CPU block.

## CPU block v10

The block begins at byte 32 and contains 6,088 unsigned 64-bit words. Words 0–6,023 are CPU block
v9. Word 6,018 must be 4. Words 6,024–6,087 hold the profile. The table indexes them from 6,024.

| Word | Meaning |
| --- | --- |
| 0 | 1: the profile is present |
| 1 | Frame limit: RAM bytes / 4096, a valid RAM size |
| 2 | User mode, 0 or 1 |
| 3 | ENABLE, 0 or 1 |
| 4 | ROOT |
| 5 | STATUS, 0–255 |
| 6, 7, 8 | VA, PC and NEXT of the last user exit |
| 9, 10 | Valid bits of the 16 code and 16 data TLB slots |
| 11 | Walk state: 0 idle, 1 directory read, 2 leaf read |
| 12 | 1 when the walk fills the data TLB |
| 13 | VPN of the walk, below 2^20 |
| 14 | Address of the walk's next read |
| 15 | Reserved, zero |
| 16–31 | Code TLB slots 0–15 |
| 32–47 | Data TLB slots 0–15 |
| 48–63 | Reserved, zero |

A TLB word holds the tag (VA bits 31–16) in bits 15–0, the frame in bits 35–16, W in bit 36 and the
status in bits 39–37. Bits 63–40 are zero. An invalid slot is zero. A valid slot has status 0 with
a frame below the limit, or status 2–5 with frame and W zero.

## Validation

Besides the rules of v20, a reader rejects a block in which:

- user mode is set without ENABLE or outside native mode;
- an idle walk has a nonzero word 12, 13 or 14, or a walk exists outside user mode, for VPN 0, or
  at an address its level and ROOT do not derive;
- a latched bus read of purpose walk does not match word 14;
- a user-mode own access or prefetch is latched at an address that is not the translation of its
  virtual address;
- the frame limit differs from the machine's RAM size.

A block that has made no edge since reset has every profile word except 0 and 1 zero. The
host-only walk read count is not stored.

## Compatibility

Readers accept v12–v21. A v19 or v20 block is read as block v10 with zero profile words. A v21
file must carry the profile, and a v19 or v20 file must not.
