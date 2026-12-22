<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0070. Move graphics page locks and set validation into software

## Context

The compact graphics controller spends most of its logic on bookkeeping. In the seed 6 fit of
build 86, `vr_control` used 3,460 ALMs, about half of a pixel processor. Most of that holds
six 256-bit VRAM page maps, three page-range generators and three 256-wide hazard tests.
They implement the
[reference masks](../../spec/devices/mmio-v14-upload.md#vram-pages-and-reference-masks):

- an upload OPEN is refused with result 4 when it touches a page of a live set;
- a set may not start while an unfinished upload touches its pages (ruling U4);
- the next run may not overwrite the pages of a raster waiting for presentation.

Each COMMIT also runs a metadata walk over the descriptor bank in `cp_walk.sv`. It checks the
frame descriptor and every valid surface (`surface.sv`) and holds the set in VALIDATING until
the verdict arrives. That walk is also where the controller gets the display pair and the page
ranges for the masks. Command words are already checked only as they run (`CHECK=0, SINGLE=1`).

[ADR 0038 §12](0038-graphics-v2-contract.md#12-amendment-simulated-cost-and-hardware-completion-owner-2026-12-13)
requires the RTL to validate the command stream and enforce access, extent and command-count
limits. The owner's direction since then is that hardware must be capable but simple. The
contract is kept by LIBG2 and the libraries above it. A program that bypasses them and drives the
registers directly may lose its frame or its pixels. That is accepted: this is not a production
system, and it matches the resource LOST rule, which already promises nothing will still exist.

## Evidence (2026-12-19)

**Hardware without the walk.** The full `v2_review` block was simulated with the walk's verdict
forced to success, using MMIO COMMITs and a DDR model. Every bad descriptor class was also run
with the walk intact as a control.

- No access left the VRAM or framebuffer windows. The DDR bridge builds area 0 addresses from
  the VRAM base and a 21-bit word, and bounds areas 1 and 2. The walk is not needed for this.
- Local RAM indexes stayed in range. The scratch RAMs fault past their size and input reads wrap.
- Most bad descriptors only cost pixels. Writes wrap inside VRAM or TRAM, the frame retires
  and the next COMMIT works. Format 1 and space 5 are already refused cleanly while running.
- Three classes wedge the machine without the walk:
  1. A target height above 4096 hangs the walker. `cursor_y` is 12 bits (`cp_walk.sv:67`), so
     the row compare in `cp_draw.svh:61` never matches, and a running walk cannot be cancelled.
  2. A band target of width or height 0 sends 4095 to the band store and parks the CP.
  3. A transfer past a local RAM's size faults the scratch RAM. Every engine fault parks the
     CP (`cp_walk.sv:255`, `cp_walk.sv:337-343`) until reset.

**Software locks.** A prototype in LIBGFX and LIBG2 (commit `cf8e657`) builds each set's mask
from the bank just before COMMIT, follows the live sets through the status registers and tests
pages before OPEN. It left the hardware test in place as a check. Over 1,048 OPENs it predicted
all 68 refusals the reference model made, with no misses and no false blocks. It costs about
1,000 instructions per COMMIT and about 30 per upload chunk. One library copy cannot see sets
committed by other tasks, such as the kernel console or a scene lessee.

## Decision (owner, 2026-12-19)

1. **No validation at COMMIT.** The metadata walk, the `surface` checker and the VALIDATING
   state are removed. A COMMIT moves straight to PENDING. Descriptor checking moves to the debug
   library `LIBG2D.O`, as ADR 0038 §11 already does for command words.
2. **Containment while running.** The existing run-time refusals stay: the `bad_run` path drops
   the frame, reports a code and word index, and the next COMMIT runs. One check is added.
   `set_target` refuses width 0, height 0 and height above 4096, because the walker would
   otherwise hang without ever reporting a fault.
3. **A severe fault loses the device.** Outside the surfaces in VRAM, graphics state is
   immediate: lists, descriptors, TRAM, map and band RAM, palettes, Copper selections and
   uploads are all sent again by software. A severe fault is any memory reply error to the
   engines (a scratch, band store, refill or DDR bridge rejection, reported today as code 10),
   an upload drain rejection, or a scanout request or response error. Each of these latches
   until reset today. On one, the hardware does not try to recover the frame. It stops and
   resets its own engines, raises a sticky LOST status and an interrupt, and refuses work until
   software acknowledges it. The kernel treats LOST as an epoch change, so every LIBG2 call
   returns `CONS32_DEVICE_LOST` until `g2_restore` sends the session's content again, as it
   already does after a screen loan. The hardware does not clear VRAM, but nothing in it is
   promised: the library marks every asset lost, as for any epoch change. After an engine fault
   scanout keeps the shown raster. After a scanout fault it restarts on VRAM 0, because the
   published raster may be the one that faulted. LOST is GFX_STATUS bit 11, raises interrupt
   source 10 once, and is acknowledged by writing GFX_CONTROL bit 2. COMMIT is refused with
   Busy and an upload OPEN returns result 1 while it is set. Command refusals (codes 1 to 9) are
   not severe:
   they drop the frame and report the code and word index, as they do now. The pixel processor
   has no traps: every operation is defined, arithmetic wraps, there is no divide instruction,
   and a fetch outside its surface is transparent (rulings P1 and P2).
4. **Software owns the page locks.** The page maps, range generators and hazard tests are
   removed. OPEN no longer tests pages, and dispatch no longer defers on an upload. The
   libraries test pages before OPEN and drain or abort every upload before a COMMIT, as both
   COMMIT paths already do through `gfx2_uploads_drained()`.
5. **One tracker for every task.** The kernel keeps the table of live sets and their masks.
   Every library copy records its COMMITs there and tests against it, so sets committed by
   other tasks are covered. A device LOST empties the table.
6. **The display pair comes from the run.** The CP latches slot 0 when it starts the frame,
   replacing the walk's pair events.
7. **The flip interlock stays.** The single-raster test of a prior flip against the next raster
   is one gate, and the hardware starts replays and launches without software.

Direct register access that skips the libraries may now overwrite a live page, show a partly
uploaded asset or lose the device. It cannot reach memory outside the graphics windows or stop
the machine.

This supersedes the RTL item of ADR 0038 §12 for validation, rulings U2 and U4, the Open lock
test, the deferral in Visibility, and the commit states VALIDATING and REFUSED.

## Consequences

- **Specifications.** Update [command-list v1](../../spec/graphics/command-list-v1.md#validation)
  so validation codes are reported while running. Remove the masks, the lock test and the
  deferral from [the upload window](../../spec/devices/mmio-v14-upload.md), and retire result 4.
  Update the commit states in [peripherals v14](../../spec/devices/mmio-v14.md#status), and add
  the LOST status bit, its interrupt and its acknowledgement there.
- **Kernel and LIBG2.** The kernel's graphics interrupt advances `GraphicsEpoch` on LOST.
  [LIBG2 v1](../../spec/abi/libg2-v1.md#holds-and-the-epoch) gains a device fault as a cause of
  the epoch change. Programs already handle LOST by calling `g2_restore`.
- **Reference model.** The C model follows the RTL. It reports the same codes at the same
  command and does not refuse at COMMIT, so the emulator and the MiSTer agree.
- **Tests.** Tests that expect a COMMIT refusal or result 4 change to expect a fault while
  running, or a library refusal. Add a run-time test for each of the three wedge classes: the
  oversized target is refused, and the two overruns lose the device and recover after
  `g2_restore` without a machine reset. Add one for each command-word code, to confirm the
  walker refuses them while running.
- **Libraries and kernel.** The tracker is a kernel service with a versioned interface. LIBG2
  and LIBGFX use it in place of the result 4 retry. `LIBG2D.O` checks descriptors before COMMIT.
- **Snapshots.** Removing VALIDATING and the masks changes the saved graphics state. The
  implementation decides whether this needs a new snapshot payload revision.
- **Area.** The saving is measured by a refit before the change is merged. It is expected to
  come mostly from `vr_control` and the metadata walk in `cp_walk`.

## Prototype (2026-12-19)

Branch `proto/gfx-checks-sw` builds all of the decision except the C model, which keeps its
COMMIT checks and page locks and models only the LOST bit and a test strobe.

| Measure, seed 5 | Build 86V5 | Prototype |
| --- | ---: | ---: |
| ALMs | 40,253 (96%) | 37,658 (90%) |
| `vr_control` ALMs | 3,211 | 1,111 |
| Command processor ALMs | 2,934 | 2,708 |
| Worst graphics clock setup slack | +0.377 ns | +1.181 ns |

Every timing corner passed. On the MiSTer, COPBLIT, COPBLIT2 and AFTERGLOW ran, with COPBLIT's
and COPBLIT2's static regions identical to build 86V5's. LOSTTEST overran map RAM twice: each
time the device raised LOST, the kernel acknowledged it, LIBG2 returned LOST, and `g2_restore`
published again without a machine reset. The kernel tracker adds about 8,400 CPU edges to each
COMMIT, mostly reading the descriptor bank back.

## Order of work

1. Add the target check, the device LOST reset and the slot 0 latch, with the kernel's epoch
   change. They only add logic and can land alone.
2. Move the prototype to the kernel tracker on the current base, with the result 4 check kept.
3. Remove the walk, the masks and the lock test. Update the specifications, the reference model
   and the tests together. Refit, compare the area and timing, and run on the MiSTer.

## Not decided here

- The exact set of engine registers the LOST reset clears.
- Whether the simulator keeps its cost refusal from ADR 0038 §12.
- The tracker's interface and where its table lives.
