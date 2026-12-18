<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact graphics pipeline and board timing

## Runs 42a and 42b

**The board fits. V2 graphics has zero failing setup endpoints. Board
timing and the internal graphics isolation check still fail.** Two
fault-injection tests also expose protocol gaps described below. This
is a local diagnostic build.

Quartus Prime Lite 23.1std.1 build 993, physical `sys_top`, fast fit,
5CSEBA6U23I7. Each placement uses one PP, the MiSTer framebuffer, the
same 16 MHz CPU, 64 MHz graphics and SDRAM pins and 128 MHz memory
controller. The fits used identical timing constraints. There are 145
physical board pins and no virtual pins.

| Resource | [41e](compact-isolation.md) | 42a | 42b |
|---|---:|---:|---:|
| Occupied ALMs of 41,910 | 31,956 | 32,008 | 31,617 |
| Quartus ALMs needed | 28,703 | 28,632 | 28,257 |
| Registers | 26,931 | 27,399 | 27,471 |
| M10Ks of 553 | 374 | 374 | 374 |
| DSPs of 112 | 60 | 60 | 60 |

- **42a** captures graphics requests, separates upload flow control
  from presentation, registers CP dispatch and removes unused outputs.
- **42b** adds one registered issue word between the walker and the
  PP or blitter, captures input and map TRAM reads after arbitration
  and releases cold reset locally at the CPU loaders. See
  [ADR 0054](../../archive/adr/0054-compact-graphics-dispatch.md).

## Timing by destination

Each cell gives the number of failing endpoints, with worst slack
in ns in parentheses. The destination rows show setup. The totals
show all four kinds of timing check separately. Each endpoint counts
once per check at its worst corner. Counts are specific to each fit.
An endpoint may move or see a different worst path between fits.
See the [reproduction commands](README.md#timing-across-the-board).

| Destination | 41e | 42a | 42b |
|---|---:|---:|---:|
| Command processor | 3,928 (-11.577) | 0 | 0 |
| Graphics controller | 2,189 (-9.376) | 50 (-0.993) | 0 |
| Copper | 767 (-8.612) | 0 | 0 |
| Palette | 630 (-10.115) | 0 | 0 |
| Pixel processor | 436 (-2.493) | 17 (-0.283) | 0 |
| TRAM and scratch | 347 (-2.818) | 9 (-0.981) | 0 |
| Graphics DDR bridge, drain, fabric and refill | 220 (-11.124) | 0 | 0 |
| Video port, display and scanout | 105 (-10.120) | 0 | 0 |
| Blitter | 75 (-10.514) | 0 | 0 |
| Main SDRAM controller | 87 (-6.719) | 129 (-6.990) | 126 (-7.820) |
| HPS memory interface | 50 (-11.466) | 1 (-9.277) | 1 (-9.538) |
| Audio | 50 (-4.575) | 54 (-4.720) | 52 (-4.761) |
| CPU and loaders | 49 (-3.019) | 51 (-4.085) | 0 |
| Other MiSTer and board logic | 184 (-8.690) | 162 (-8.352) | 155 (-9.110) |
| All setup | 9,117 (-11.577) | 473 (-9.277) | 334 (-9.538) |
| All hold | 0 | 0 | 0 |
| All recovery | 209 (-5.556) | 206 (-5.012) | 4 (-4.448) |
| All removal | 0 | 0 | 0 |

In 41e, graphics MMIO address bits started the worst path at 7,902 of
9,117 setup endpoints. They accounted for all setup failures at the CP,
controller, Copper and palette. Of 436 failing endpoints inside the PP,
430 had their worst source in the CP. The graphics total fell from
8,697 to 76 in 42a. The worst setup failure moved from the CP to a
MiSTer memory reset. The 42a cold reset still reached 205 failing
recovery endpoints. The other was in the scaler.

42b has 334 failing setup endpoints in 30 source groups. The worst
is MiSTer reset to the HPS memory interface (−9.538 ns), followed by
reset to the warm-reset synchronizer (−9.110 ns). The SDRAM controller
has 126 setup failures, including the request toggle to address bit 11.
Audio has 52, including sample response to readback. The remaining 156
are in the board and framework. Hold passes at +0.075 ns and removal at
+0.368 ns. Recovery still fails on two loader reset registers, SDRAM
initialized and the MiSTer scaler. All 408 external SDRAM checks pass
with minimum slack +1.585 ns. No new timing exceptions were used.

The [isolation audit](report-isolation.tcl) now tests 155 directed
relationships across four models for setup and hold. All 145 original
relationships pass on 42b. Of ten additional graphics checks, nine
flagged a path on 41e, two on 42a and one on 42b. The one remaining
relationship accounts for eight UNEXPECTED rows in 1,240 checks.
These are overlapping register groups. The check deliberately fails
even when the slack is positive.

## Verification

The bus tests exercised a stalled DMA write, independent PCM,
warm restart, delayed startup, a held FIFO during blank, upload page
locks and CP error retirement. The 42b test also canceled a metadata
walk, retried, delivered 28 configuration words in order with stalls
and checked simultaneous input and map reads after a masked store.
Eight deliberate wiring changes failed the elaboration check. The
software suite and both SDRAM regressions passed.

Both simulated boards reached `ver` on cold boot after 17,649,573
guest cycles. The guest software probe ended after 36,601,786 cycles,
matching 41e. The framebuffer test checked all 307,200 pixels. These
tests do not cover every command or fault mode. Neither build has been loaded on hardware.

## CP and graphics controller interface review

The [top level](../graphic/compact/v2_review.sv) connects the CP to
the controller, PP and blitter through declared ports. There is no
direct CP connection to the CPU, DMA lists, PCM, Copper or DDR pins.
The controller still makes decisions from several different replies
on one edge. A single combinational path can traverse several bus
interfaces.

| Link | Consumer | Finding |
|---|---|---|
| Guest address and 70-bit transaction | Controller | The address claim returns immediately. The graphics clock captures the transaction before local work. The unused authority bus is gone. |
| Controller to CP dispatch | CP and slot store | Seven registered bits travel together. The controller counts a start when it gives permission. CP acceptance also depends on its local state. There is no acceptance reply. |
| CP to controller | Dispatch and presentation | Running, complete and failed return on three bits. The 34-bit event bus also carries metadata, a verdict or an execution error. The controller derives an execution failure from complete, event kind zero and data bit 31. |
| CP to PP and blitter | Shared issue port | One registered 45-bit word. Only the addressed receiver can consume it. READY reaches the walker's space test combinationally. DONE and FAULT reach its scoreboard. These are bus replies. |
| Drain to controller | Upload port | Space throttles a FIFO write. Visibility gates page unlocking. These signals no longer stop unrelated presentation or CP cancellation. |
| Controller to Copper | Register port | An explicit RELEASE sends a disable write through the mapped control register. A list error no longer synthesizes that write. |
| Controller to memory fabric | Write protection | The fabric supplies an address, byte enables and a check request. The controller authorizes a write using the displayed raster range. The upload owner bit is driven but unused. |

### Fault and completion risks in 42b

Two targeted Verilator probes reproduced problems outside normal boot.
The probes used temporary benches and did not change production RTL.

1. **A fatal engine fault can leave the two devices disagreeing.**
   [The walker](../graphic/compact/cp_walk.sv) pulses failed for one
   graphics clock and parks in ABORTED. [The CP](../graphic/compact/cons32_cp.sv)
   remembers the fatal condition. [The controller](../graphic/compact/vr_control.sv)
   sees the pulse but has no persistent fault or acknowledged start.
   Injecting a scoreboard fault at each of four phases produced a second
   STARTED event on replay with the CP idle. A subsequent accepted COMMIT
   remained in validation for 1,000 observed guest ticks while CP checking
   was false. Ordinary invalid-list retirement uses a separate path.
   A candidate fix is a persistent fault on the existing reply bus and
   a defined rejection for further edits and commits until reset.
2. **One configuration word can still be pending at completion.**
   With an empty list, holding PP READY low at the last initialization
   word left 27 words delivered, address 27 valid in the issue register
   and complete asserted. This forced stall tests the interface. It
   does not establish that normal PP operation stalls there. The
   [scoreboard](../graphic/compact/cp_score.sv) tracks groups, rows and
   blits, while configuration is counted on enqueue. Retirement should
   also account for pending configuration delivery.

### Remaining combinational paths

A successful completion can bypass the CP retirement register.
Controller finish and publish can choose the next raster and feed the
write-protection decision in the same clock. The same decision can
apply Copper and palette state. Registering a presentation snapshot
would require protecting both sides of the page transition and
checking same-blank behavior. The issue adapter can also accept a new
word as the previous word departs. If the READY return path needs
buffering, a second slot can absorb a word while the registered
backpressure propagates.

### What survived routing on 42b

The worst selected setup examples below use TimeQuest register paths.
A physical dependency can exist through the shared bus even when there
is no explicit device-to-device port. Timing alone does not establish
that a transaction occurs or that every path is logically sensitizable.

| Source → destination | Setup (ns) | What is on the path |
|---|---:|---|
| Walker → PP | No path | The registered issue word stops the old path. |
| Drain → walker | No path | Release and cancellation are separated from FIFO waits. |
| Walker → blitter | +3.746 | **Flagged.** Reason bit 2 → complete → controller decision → next raster → fabric block → DDR accept → blitter beat bit 1. The issue register is outside this path. Worst hold is +2.021 ns. |
| Walker → HPS DDR | +2.649 | The same publication and raster protection decision drives write admission. |
| Walker → Copper | +2.930 | Completion feeds the common MMIO READY logic and then Copper RAM write enable. |
| Drain → CP store | +2.330 | Physical FIFO availability feeds common MMIO READY and the descriptor RAM write enable. |
| Controller → CP store | +0.251 | Registered MMIO address to the edit data mux. |
| PP → blitter and reverse | +5.272 and +7.782 | Shared scratch RAM conflict arbitration and ready return. |
| PP and blitter → walker | +4.654 and +4.597 | Result and fault reply to scoreboard or walker. |

Keep the write-protection check. A registered publication snapshot
could remove the remaining flagged route. Qualifying each endpoint's
write enable with its own local acceptance before combining CPU replies
would also remove the physical FIFO-to-edit and fault-to-Copper paths
through the shared READY logic. Neither change is included in 42b.
