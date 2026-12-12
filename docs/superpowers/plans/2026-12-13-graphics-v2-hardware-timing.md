<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Graphics V2 · Completion-driven RTL and measured timing

**Goal** — Keep the simulator's deterministic C. Complete RTL frames when work drains.
Preserve independent display refresh, publication and existing software waits.

**Architecture** — Use two command and descriptor slots. The CPU fills the free slot.
COMMIT freezes it. COMPLETE releases the finished slot and selects its ready successor.
VBlank owns the display flip. Track completed presentations separately
from execution. Observe both paths through host debug counters. Leave the Phase 1
profiler in host software.

**Tech stack** — C17 reference and Odin host, existing guest compiler, Verilator and
Cyclone V synthesis in the target RTL project. This checkout contains no board RTL.
The RTL filenames below are proposed paths relative to that project.

**Spec** — [ADR 0038 §§12–13](../../adr/0038-graphics-v2-contract.md),
[MMIO profiles](../../../spec/devices/mmio-v14.md#frame-timing-profiles),
[command validation](../../../spec/graphics/command-list-v1.md#validation),
[RTL map](../../research/graphics-v2-rtl-map.md) and
[board measurements](../../fpga-and-verification.md#graphics-v2-frame-timing).

## Rulings and dependencies

| Item | Decision or open issue | Consequence |
| --- | --- | --- |
| T1 | No predicted frame deadline in RTL | Retain the upload window's independent timing rules |
| T2 | Separate slot availability and publication | A transient COMPLETE can be missed. A slot waiter needs a durable writable condition and a wakeup independent of display IRQs |
| T3 | Owner review needed for capability encoding | Prefer a static indication of hardware timing with existing simulator reset values preserved. Allocate no bits until agreed |
| T4 | Owner review needed for non-draining hardware | Preserve ownership until safe. The simulator cost cap cannot prove a board recovery deadline |
| T5 | Exactly two list slots | A queued list is immutable. Display state must survive immediate reuse of the completed slot |

**Simulator status, 2026-12-13.** Dispatch now follows readiness. COMMIT freezes the
producer slot. Slot waits yield independently of refresh and publication waits use
`PUBLISHED_COMMIT`. The simulator preserves incremental writes by returning a slot
with the submitted bytes. The [handoff tests](../../../tests/components/gfx2_transfer_frame_test.c)
exercise two refresh phases. Board drain, slot storage, counters and fit remain to be verified.

Tasks 1 and 2 establish the comparison and event contract. Task 3 needs T3 and T4.
Task 4 uses the results of all three. No new TRAM policy, DMA redesign or PP count is assumed.

### Task 1 · Freeze common observations

**Files** — Use `tests/components/gfx2_frame_test.c`, `hardware/devices/gfx2_frame.c`,
`hardware/devices/gfx2_walk.c` and `tools/gfxdiff/main.odin` as references.
Create board test vectors in `sim/gfx2_frame_vectors` in the RTL project.

**Interface** — Input list, descriptors, starting memory, upload and STOP events.
Expected pixels, memory effects, refusal index, frame state, page indices and IRQ order.

- [ ] Run `PATH="/usr/bin:$PATH" make test-devices test-libgfx-v2`. Keep exact C and replay
  assertions for the simulator. Record the machine sizes and source revision with each vector.
- [ ] Include an empty list, a transfer, a banded draw and a multi-pass no-flip frame.
  Inject a malformed command after a prefix that exceeds simulated C. Expect cost refusal
  in simulation and the later structural failure on RTL, with no partial effects.
- [ ] Check the common subset by matching corresponding publications and page contents.
  Keep performance counters out of pass criteria.

### Task 2 · Dispatch on readiness in the model and RTL

**Files** — Review `hardware/devices/gfx2_frame.c`, `gfx2_commit.c`, `gfx2_valid.c`,
`gfx2_surface.c`, `gfx2_upload.c` and the V2 snapshot state. In the RTL project, modify the frame controller and its testbench
(proposed `rtl/gfx2_frame.sv` and `sim/gfx2_frame_tb.sv`).

**Interface** — The CP ends issue. The PP, blitter and memory interface establish successful
drain. The sequencer owns COMPLETE, publication and restart. Use the actual port handshakes
from the RTL project. Draw the schedule and identify the owner of each signal first.

- [x] Model A and B as physical slots with ownership states. Replace the three-copy
  rotation and pending replacement. Define slot selection, frozen writes, validation,
  refusal, no-successor and persistent replay. Keep full 32-bit bus addresses.
- [x] Save presentation identity and display state before slot reuse. Specify front
  reads, no-flip passes and handling of successive completions. Audit upload locks,
  page lifetimes and STOP. Version new state and snapshot validation.

- [x] In the simulator, move dispatch eligibility outside the VBlank path. Keep C as
  the simulated execution duration. Test a pending set at completion, a late commit
  while idle and an upload clearing between blanks. Retain the Phase 1 results as a
  historical baseline. Capture actual start edges because starts can now share a blank.
- [ ] Use the [two-slot fixture](../../fpga-and-verification.md#graphics-v2-frame-timing).
  Release A at 20 ms, select B and overwrite A before VBlank. Present the original
  A result. Move VBlank and verify the same handoff. Block a write in B and verify
  A remains writable. Exercise release, repeat and restore with a result waiting.

- [ ] Exercise final write acceptance before VBlank with visibility delayed until after it.
  Expect IRQ 6 and unchanged fronts at that blank. Publish once on the following blank.
- [ ] Exercise completion before, on and after VBlank. When all events coincide, expect
  publication, new start if eligible, then the ordinary blank. Repeat with STOP, ONCE,
  a deferred upload and independent raster and scene flip masks.
- [ ] Implement the transitions without a cost calculator or frame-based clock hold.
  Check read-only zero cost words and unchanged access refusals. Test memory backpressure
  and a failed drain. A failed frame must never become visible.
- [ ] Fit the controller alone and integrated. Report the incremental ALMs, M10Ks, DSPs
  and timing slack. Retain full 32-bit bus addresses. Reuse existing DMA handshakes.

### Task 3 · Qualify software waits and ownership

**Files** — Review `compiler/runtime/include/cons32_gfx2.h`, `kernel/gfx_device_v2.c`,
`kernel/gfx_device.c`, `kernel/timing/graphics_wait.c`, `system/libgfx/v2_fence.c`,
`system/libg2/frame.c`, `system/libg2/host.c`, `system/libg2/shadow.c` and `system/libg2/raw.c`. Extend `kernel/test/graphics_wait_test.c`
and `kernel/test/graphics_hold_v2_test.c` where applicable.

**Interface** — Frozen LIBGFX layout, existing LIBG2 fences, GraphicsWait and BlitWait.

- [ ] Resolve T3 and T4 before changing guest detection or recovery. Model delayed drain
  in the hardware testbench. Keep both libraries' software estimates distinct from actual time.
- [ ] Wait for a free slot independently of STARTED and PUBLISHED. Exercise completion
  with no ready successor, validation refusal, and a race between checking and sleeping.
  A waiter must make progress without a display interrupt. Preserve nonblocking BUSY.
- [ ] Key incremental list and descriptor writes by slot or invalidate the shadow on
  a slot change. Alternate A, B, A with different initial contents. Compare against
  full rewrites, including the shared owner and scene gates.
- [ ] Replace the assumption in `published_through` that starting a successor retires
  the previous fence. Check that a STARTED wait can wake at dispatch, a PUBLISHED
  wait stays blocked through early starts, and a missed transient COMPLETE loses no
  wakeup. Include merged commits, no-flip intermediate passes and counter wrap.
- [ ] Exercise zero timing fields while RUNNING, an epoch change, a single frame longer
  than 64 blanks and release with an outstanding write. Check busy returns and ensure
  no new owner can reuse storage before quiescence. Verify recovery with a stuck channel.
- [ ] Run `PATH="/usr/bin:$PATH" make test-kernel-v2 test-libg2 test-libg2-lend`.
  Preserve exact bind-cost expectations for the simulator only.

### Task 4 · Compare the predictions to the board

**Files** — Add observation to the board debug interface (proposed
`rtl/debug/gfx2_events.sv`). Use `tests/benchmarks/pp-v2.sh` and its JSONL reports as
the workload manifest. Record paired measurements in `docs/research/perf-log.md`.

- [ ] Run `PATH="/usr/bin:$PATH" make bench-pp-v2`. Replay matching cases at board sizes.
  Identify each run by bitstream, clock frequencies, list, frame sequence and starting state.
- [ ] Timestamp start, COMPLETE and publication in one clock domain. Count blanks and flips
  separately. Compare 17 ms and 20 ms workloads against the VBlank-gated baseline.
  Record idle time waiting for pages separately from time waiting for a validated list.
- [ ] Report predicted and measured durations, publication waits, DDR contention and the
  fit delta with counters enabled. Investigate discrepancies before proposing new constants.

Run `PATH="/usr/bin:$PATH" make test` before each commit and
`PATH="/usr/bin:$PATH" make test-desktop` for desktop changes. Benchmarks remain separate.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
