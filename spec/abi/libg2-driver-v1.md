<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# G2 driver v1 · Trusted V2 writes

The [CORE backend](../../system/libgfxcore/backend.c) calls the immediate
driver defined in [aevum_g2_driver.h](../../compiler/runtime/include/aevum_g2_driver.h). Use
`build/libg2-driver.o` or `/SYS/LIB/LIBG2DRV.O` for the driver and its session operations. Both
require V2. Use `build/compat/libg2-driver.o` only for the obsolete `emulator_2` profile. Link one
G2 implementation per program. Existing [LIBG2 v1](libg2-v1.md) builds keep their checked raw entry
points.

## Ownership

CORE owns the working set throughout a managed session. Direct callers
take exclusive responsibility for it under [ADR 0040](../../archive/adr/0040-graphics-core-and-g2.md#direct-g2-access).
Enter [raw mode](libg2-v1.md#raw-list-mode) with `g2_open` and
`g2_raw_begin` before the first write. Never issue direct writes while
CORE owns the session. Even a valid write can invalidate cached state.

CORE starts a managed session with `g2_driver_open(mode, flags)`. It checks
the same inputs as `g2_open`. After close, only the same task can start
another managed session in the same mode. Each open calls GraphicsAcquire
and publishes a fresh bind frame. A pending desktop handover can return BUSY.
Within one claim, a managed rebind requires the same graphics epoch
and a previous managed session. Direct `g2_open` still allows one session
per claim. After a loan return, normal fresh acquisition rules apply.
See [ADR 0049](../../archive/adr/0049-managed-graphics-rebind.md).

## Caller contract

The driver trusts the selected mode, pointers, flags, indices and lengths.
Supply stable, word-aligned RAM for every nonempty input and a writable
word for the commit fence. Counts are in elements. The calls return
`AevumDeviceStatus`. Violating a precondition can damage the working set
or other memory before any device refusal.

| Call | Required arguments and effect |
| --- | --- |
| `g2_driver_upload_rows(asset, offset, bytes, width, rows, stride, done)` | Upload packed rows at the specified byte pitch and report the completed byte count. |
| `g2_driver_words(first, words, count)` | Write a consecutive run in the 1,024-word list, with first at most 1,024 and count at most 1,024 minus first. |
| `g2_driver_slot(slot, words)` | Write all 16 words of slot 1–254. A surface write updates tracking for upload and asset lifetime checks. |
| `g2_driver_patch(patches, count)` | Write an array of `AevumG2Patch` triples in order. Use slots 32–254 and word offsets 0–15. Repeated writes to a word take effect in order. |
| `g2_driver_patch_commit(patches, count, flags, fence, written)` | Apply the patches in order and commit once. Supply separate writable words for the fence and the number of patch words written. The count is returned even on failure. Only acceptance updates the fence. |
| `g2_driver_commit(flags, fence)` | Use only the raw repeat and raster or scene flip bits. Commit the current working set and return the accepted stamp through the fence pointer. |

A zero count reads no input. The combined call still commits the working
set. It accepts the same patch triples and flags as the individual calls.
The commit guard can include up to 13 final patches. The frame flags,
CONTROL and COMMIT take the other three writes. A longer final run gets
its own guard. A refused commit leaves all patch writes in the working
set. A guard failure can leave a prefix applied.

Before writing a list or descriptor, the driver checks for a free commit
slot and a started predecessor. When both hold, it goes directly to the
guard. Otherwise it uses the bounded slot wait, including its checks for
discarded submissions. With interrupts off it returns BUSY if it would
have to wait. Each nonempty run uses
[guarded spans](libg2-v1.md#guarded-spans) of up to 16 writes with an
ownership and graphics epoch check inside every span. A failed guard
leaves earlier spans applied. The caller must recover partial writes.
Surface slots require whole writes because a partial patch would leave
the recorded asset references stale.

## Numerical jobs

`g2_driver_pp_check(caps)` requires a single-raster session and all requested
[PP capabilities](../graphics/pp-compute.md). Use bit 0 for extended programs,
bit 1 for the job port and bit 2 for VRAM tables and palettes. A missing
capability returns FAULT_UNAVAILABLE.

`g2_driver_compute(first, bytes, out)` runs the numerical working list once
with no raster flip. The caller must check bits 0 and 1, a nonempty range
inside the final result and a writable RAM destination. Offsets and lengths
count visible bytes, excluding row padding. The destination may be unaligned.
The driver checks the job token and session on each poll and releases the
job on completion or refusal. Discard partial output after any error.
Use [`core_readback`](libgfxcore-pp-v1.md#numerical-results-and-vram-tables)
for checked submission.

## Glyph transfers

These immediate operations require an owned 1024 session and nonempty
rectangles within the 128 × 96 glyph map. They bypass the list and commit
slot. The caller checks geometry before entry. On a machine without a glyph
plane, such as V2, they return `AEVUM_DEVICE_FAULT_UNAVAILABLE` and write nothing.

- `g2_driver_glyph_rows(x, y, cells, stride, count, rows)` writes a
  rectangle from aligned RAM. Stride is in words from count to 65,536.
- `g2_driver_glyph_fill(x, y, w, h, cell, edge)` writes the packed word
  `edge` at both ends of every row and uses FILLW for the interior
  `cell` words. A width of one or two writes only `edge`.
- `g2_driver_glyph_move(dx, dy, sx, sy, w, h)` moves a rectangle inside
  the map, working bottom up when the destination starts below the source.
  Rectangles starting on the same row must be disjoint.

One guard covers at most 256 cells and at most eight rows. Each group
contains whole rows. A single RAM row uses MOVEW. A multi-row RAM upload
uses a fresh MOVER descriptor for each group. Map moves use MOVEW in
dependency order because adjacent source and destination rows may overlap.
A source overlapping data stack homes uses the checked scalar path in
spans of up to 16 words. Every guard checks ownership and epoch before
writing. A handover may leave earlier groups visible.

## Compute readback and timings

`g2_driver_compute(first, bytes, out)` requires a nonempty range of visible
bytes in the final result and a writable RAM destination of that length.
The destination may be unaligned. The driver checks the session, epoch
and job token for each burst. It checks FIFO availability before each
pop, leaves the guard on empty or after 16 words and copies the
little-endian data to RAM with the caller's interrupt state restored.
It skips row padding and excludes unused bytes from the final word.
A failed call can leave a prefix in the output buffer.

The split path uses g2_driver_job_start to obtain a device token,
g2_driver_job_poll to observe progress and g2_driver_job_finish to
wait and release. The caller checks the token's range, buffer and
profile at the managed boundary. Bank 2 uses the CPU reader. Banks 0
and 1 select direct compact list DMA. A zero length releases the result
without a download.

The compact engine increments both COPY addresses, so each descriptor
copies one word from the fixed FIFO port directly to its final RAM word.
Each 16-word burst starts only after the full burst is available. The
final burst can be shorter. The driver caches a plan for up to 256 words
per destination window. It rejects a running bank or one with pending
events. FIFO waits occur outside the graphics guard. A ready list runs
inside one guard to prevent task or screen handover during writes to RAM.
After 256 unsuccessful status probes the driver stops the list and
reports IO. The caller must own the bank for the whole transfer.

After a successful nonempty readback, call
`g2_driver_compute_times(&job, &download)` with two writable words.
Both values are guest TimeEdges deltas. The job starts just before
the start register write and ends when finish requests the download.
Download starts there and includes requesting and copying the result.
Both include polling, guards and scheduling. For a split job, time spent
on other CPU work or preparing the initial DMA plan before the download
request counts toward the first interval. Measure finish around the API
call for a complete comparison. Failed jobs retain the last sample.

## Commit and recovery

Commit waits for the previous submission to start and for uploads to
drain. It sets STOP and ONCE for the copy window and settles PENDING
before returning. An accepted submission records its surface references
and issues a fence usable with `g2_frame_wait`. A device refusal returns
INVALID, leaves the fence word untouched and resumes a previous repeating
list. Read `g2_raw_result` for the refusal code and command index.

With interrupts masked a required sleep returns BUSY. CONFLICT suspends
writes. On LOST restore the session, enter raw mode again and repopulate
the working set. The driver allocates no resources, builds no scene and
performs no automatic rollback.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
