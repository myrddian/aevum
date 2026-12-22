<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0076. Driver requests for what a trap cannot carry

**Status:** Accepted by the owner on 2026-12-20. Extends the trapped devices of
[0069](0069-resumable-protected-entry.md).

## Context

[ADR 0069](0069-resumable-protected-entry.md) gives protected programs their devices through
trap-and-emulate drivers: a single-word load or store to a driver's page faults, and the kernel
performs it once on the program's behalf. Kernel ABI v17 does this for the sound page
(`kernel/protected/vxd_sound.c`), and a program's code runs unchanged.

A survey of the graphics libraries (`system/libg2`, `system/libgfx`) found what that cannot carry:

- **Block moves onto a device page.** Uploads push words into the upload window `F0270000` with
  `__builtin_movew` (`asset_upload.c`, `v2_upload.c`, `driver_glyph.c`). A multiword instruction
  that faults on a device page ends its program under 0069.
- **Interrupts off.** 28 guarded spans in libg2, and libgfx's upload, call `gfx_irq_save`, which
  executes `di`. That is privileged in user mode. The spans keep the owner check and the device
  writes after it from being split by an interrupt that takes the screen away.
- **Paired reads.** `part.c` turns interrupts off only to read a commit's result and its sequence
  as one pair.
- **RAM addresses in a device.** The PP download (`libg2/download.c`) programs a compact DMA bank
  with the RAM address of its tables and of its destination.

Graphics V2 itself never sees a main-RAM address: every address in a slot, list entry, upload
destination or PP job is a VRAM or TRAM offset, which a driver range-checks without translation.
The doorbells, COMMIT and upload OPEN, already reach the device only through the kernel calls
`GraphicsCommit` and `GraphicsUploadOpen` (kernel ABI v15), which the page tracker of
[ADR 0070](0070-graphics-checks-in-software.md) validates.

## Decision

### One request entry

The kernel exports one call to every task:

```c
int32_t DriverRequest(uint32_t driver, uint32_t op, uint32_t a, uint32_t b, uint32_t c);
```

It selects a driver by number and calls its entry for `op` with three argument words, as a
VxD's service table or `DeviceIoControl` does. Each driver keeps its own table of operations, and
a new operation needs no new export. A pointer argument is a virtual address of the caller, which
the driver checks and copies through the caller's tables as any system call does. An unknown
driver or operation returns `KERR_NO_SERVICE`.

The same call serves privileged and protected callers. A library takes the request path only
when the caller is protected, which operation 0 of every driver reports, and keeps its direct
register path otherwise, so programs that run privileged today are unchanged.

### Graphics requests (driver 1)

| Op | Request | Replaces |
| --- | --- | --- |
| 0 | `PROBE`: 1 when the caller is protected, else 0 | — |
| 1 | `UPLOAD(src, words)`: copies the caller's words into the open upload, a page at a time | `movew` to `F0270000` |
| 2 | `RESULT(out)`: writes COMMIT_RESULT and COMMIT_SEQ, read together with interrupts off | `part.c`'s paired read |
| 3 | `DOWNLOAD(dst, bytes)`: runs the PP download into the caller's `dst` as a kernel job | `download.c`'s DMA bank |

`UPLOAD` refuses unless the caller owns the graphics claim at the current epoch and an upload is
open. `DOWNLOAD` uses the job layer of ADR 0075 (on the `feat/compact-seq` branch) where
it is merged, and the CPU pop loop of `JOB_DATA` until then.

### Guards in protected mode

A protected library's guard does not disable interrupts. The kernel emulates the guard's own
instructions, so the libraries run unchanged: `DI` and `EI` do nothing, and `RDCTX 7` reads the
user's IE, which is set, so a library sleeps where it would with interrupts on. `RDCTX 2` and `3`
read the data stack's limit and base for libgfx's block-move test. Any other privileged
instruction still ends the program. The guard's owner check still runs, and every
access after it is a trapped access that the driver performs inside the kernel, atomically, with
the owner checked again. When the screen is taken in the middle of a span, the driver
drops the span's later writes and its loads read zero, and the library sees the lost claim or the
new epoch at its next doorbell, as it does today when the device reports LOST. Graphics stay an
immediate-mode device whose state the software rebuilds after a loss (ADR 0070).

### Trapped graphics pages

The graphics driver traps single-word loads and stores to the GFX2 register page, the Copper
banks, the slot and list windows and the palette. It performs each for the claim owner. Slot
words are checked where a privileged program's are, by the page tracker when `GraphicsCommit`
runs. COMMIT and upload OPEN stay kernel calls, which check the claim for a protected caller, and
a protected store to COMMIT, to the upload's DEST, LENGTH or OPEN, or to a `GFX_CONTROL` bit other
than STOP, ONCE and LOST_ACK ends the program. Shadow
pages for the descriptor windows (0069's table) are a later optimisation, made only if the trap
cost is measured to matter.

## Consequences

- No RTL change. The kernel gains `DriverRequest`, the graphics driver's trap table, four
  request operations and the emulation of `DI`, `EI` and three `RDCTX` selectors. A `MOVEW` or
  `FILLW` that faults on a driver's page is finished in that one exit, unit by unit through the
  driver, so libg2 and libgfx keep their block moves into the upload window, the slots and the
  glyph map unchanged. Rectangle operations into device pages, which libgfx's direct glyph-row
  path uses, are not emulated yet.
- A guarded span is no longer atomic for a protected program; each access is. A program that
  loses the screen mid-span keeps running and rebuilds, rather than being stopped.
- Trapping every slot, list and Copper word costs a kernel entry per word. A frame of a few
  hundred slot words stays within a frame's budget, but a measurement decides whether shadow
  pages are needed.
- The sound driver may move its claim-time operations to requests later; the disk and data-link
  adapter of [ADR 0074](0074-scsi-style-io-adapter.md) can use the same entry.

## Verification

- The protected test program takes the graphics claim, writes a slot and a list through trapped
  stores, uploads through `UPLOAD`, commits through `GraphicsCommit`, and reads the result with
  `RESULT`. The CPU cannot read VRAM, so the upload is checked by its drain (`UPLOAD_STATUS`
  idle, `UPLOAD_REMAINING` zero) and the result pair against `COMMIT_SEQ`.
- A protected write to a slot after the claim is taken away is dropped and the program goes on.
- An unknown driver or operation returns `KERR_NO_SERVICE`; an `UPLOAD` without an open upload
  or the claim is refused.
- The same checks run on the C model and the RTL `--mmu` bench, then on the MiSTer.
