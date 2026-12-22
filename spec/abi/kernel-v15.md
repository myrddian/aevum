<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# CONS-32 kernel ABI v15 · Graphics page tracker and device LOST

The kernel implements [ADR 0070](../../archive/adr/0070-graphics-checks-in-software.md)
decisions 3 to 5. The compact core relies on the kernel for page exclusion.
The full reference machine retains independent page checks for comparison.

This extension to [kernel v14](kernel-v14.md) appends three exports at profile indices 126 to
128, after `GraphicsYieldOnAcquire`. Earlier indices are unchanged.

| Export | Contract |
| --- | --- |
| `U32 GraphicsCommit(void)` | Writes COMMIT through the tracker and returns the COMMIT_SEQ read after it. 0 on a V1 machine, where nothing is written |
| `U32 GraphicsUploadOpen(U32 vram, U32 bytes)` | Writes one upload OPEN and returns its result (0 to 4), or 4 with no OPEN when a live set holds a page of the range. 3 on a V1 machine |
| `I32 GraphicsLocks(U32 shadow, U32 *stats)` | Probes only. Copies the eight counters below to `stats` unless it is NULL, and sets shadow mode, in which every OPEN reaches the device. Returns 0 |

Call `GraphicsCommit` and `GraphicsUploadOpen` with interrupts off, in the caller's guarded span.
Neither takes the kernel lock or tests ownership. LIBGFX and LIBG2 make every COMMIT and every
upload OPEN through them.

## The page tracker

One table in the kernel serves every task. `GraphicsCommit` first drops the sets the device has
finished with. It then reads the working set's reference mask from the descriptor bank, before
the COMMIT, where the bank reads without the copy window's wait: the pages of each valid display
pair of slot 0, and the extent of each valid roleless surface in slots 1 to 31 with VRAM space
or MANAGED set, as in [the upload window](../devices/mmio-v14-upload.md#vram-pages-and-reference-masks).
Pages are 64 KiB and the mask has 256 of them; pages above 16 MiB fold onto it, which only adds
locks. The mask is recorded under the new COMMIT_SEQ. The table holds eight sets; a full table
drops its oldest set, which then counts as committed around the tracker.

A set holds its whole mask while it is pending, or while it is active and the device is not
stopped. It holds its display pairs from its start until its result is published. It is
dropped when it leaves the slot without starting, or when a later set has started and the set's
own result has been published. The newest started set is kept, since clearing STOP runs it
again. The tracker reads COMMIT_SEQ, FRAME_COMMIT, PUBLISHED_COMMIT, GFX_STATUS and GFX_CONTROL
to decide.

On compact hardware, every OPEN is checked against the page masks, including an OPEN
made while a previous upload is draining. The device could become idle before the write.
A valid request overlapping a held page, or a request while a live mask is unknown,
returns 4 without writing OPEN. Unknown masks count as both UNKNOWN and SKIPPED.
The full reference machine can adjudicate busy requests and unknown masks itself.

Only the current graphics owner may call GraphicsLocks from user mode. A non-owner or
a request for shadow mode on compact hardware receives KERR_REFUSED. Changing the epoch
clears shadow mode. Counters are cumulative.

The kernel's bind frame is committed through the tracker too. On a device that still tests
pages, such as the emulator, the device's result is compared with the prediction:

| Counter | Meaning |
| --- | --- |
| 0 CHECKS | OPENs made or predicted |
| 1 SKIPPED | Predicted locked, so not written |
| 2 MISSED | Predicted free, refused by the device with 4 |
| 3 CONFIRMED | Shadow mode: predicted locked, refused with 4 |
| 4 FALSE_BLOCKS | Shadow mode: predicted locked, accepted |
| 5 UNKNOWN | A live set had no known mask |
| 6 COMMITS | Sets recorded |
| 7 LOSTS | Device LOSTs acknowledged |

`kernel.h` names them `CONS32_LOCKS_CHECKS` to `CONS32_LOCKS_LOSTS`, and `CONS32_LOCKS_STATS`
is 8.

## Device LOST

GFX_STATUS bit 11 (`CONS32_GFX2_LOST`) is set by the device after a severe fault and stays set
until software writes GFX_CONTROL with bit 2 (`CONS32_GFX2_LOST_ACK`), a write-one strobe that
GFX_CONTROL does not keep. The kernel looks for it at every vertical-blank interrupt and inside
`GraphicsEpoch`, which every LIBG2 and LIBGFX span reads, so a library sees the change at its
next span and the kernel at most a frame late. On seeing it, with interrupts off, the kernel:

1. writes GFX_CONTROL with STOP, ONCE and LOST_ACK, the control state a bind frame leaves;
2. empties the page tracker, and takes the COMMIT_SEQ it reads now as seen;
3. raises `GraphicsEpoch` once, which also wakes every `GraphicsWait` sleeper.

The owner keeps the screen, and nothing else changes: no working bank is zeroed, no bind frame
is published and no type-9 event is queued. LIBG2 calls then return `CONS32_DEVICE_LOST` until
`g2_restore` ([LIBG2](libg2-v1.md#holds-and-the-epoch)). A LIBGFX session rebuilds the device
from its history at its next call, as after a hold. On a device without LOST the look is one
register read.

The emulator's model never raises LOST by itself. For tests, a write of GFX_CONTROL with bit 3
set raises it; the RTL ignores that bit.
