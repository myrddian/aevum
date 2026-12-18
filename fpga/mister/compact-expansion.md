<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact MiSTer 44a placement and expansion options

**All constrained paths passed at all four timing corners.** This is a local
FPGA build. A physical boot, external video signalling and peripheral behavior
have yet to be verified on a MiSTer.

## Board result

Quartus Prime Lite 23.1std.1 build 993, Cyclone V 5CSEBA6U23I7, physical
sys_top. The [board changes](../../archive/adr/0056-mister-wrapper.md) and
standard fitter effort were applied together. The comparison measures
their combined effect. Clocks remain 16 MHz CPU, 64 MHz graphics, 128 MHz
memory controller, 64 MHz SDRAM pins and 25.6 MHz input video.

| Metric | [43a](compact-clocks.md) fast | 44a standard | Available after 44a |
|---|---:|---:|---:|
| Occupied ALMs | 31,744 | 32,328 | 9,582 of 41,910 |
| Quartus ALMs needed | 28,357 | 28,975 | 12,935 by this estimate |
| Registers | 27,414 | 28,752 | |
| M10Ks | 374 | 374 | 179 of 553 |
| DSP blocks | 60 | 60 | 52 of 112 |
| PLLs | 3 | 3 | 3 of 6 |
| Physical / virtual pins | 145 / 0 | 145 / 0 | |
| Failing setup / recovery endpoints | 28 / 1 after reanalysis | 0 / 0 | |
| Failing hold / removal endpoints | 0 / 0 | 0 / 0 | |

The standard compile took 37 min 20 s. The RBF is 3,999,424 bytes.
The post-fit checks ran separately. All 145 package assignments matched,
all 1,240 isolation rows passed, and all 408 SDRAM checks had paths and
positive slack. The minimum SDRAM read setup margin was 1.601 ns.
All values below are minima in ns across the four models.

| Check | Setup | Hold |
|---|---:|---:|
| Whole design | +0.126 | +0.047 |
| Scaler luminance first stage | +1.039 | +0.240 |
| Scaler luminance final stage | +2.050 | +0.260 |
| Horizontal filter sums | +1.253 | +0.582 |
| Horizontal sum to output | +2.480 | +0.236 |
| LED source to first receiver | +4.221 | +0.584 |
| LED receiver to expander | +15.361 | +0.990 |
| Board reset to first DDR receiver | +3.162 | +1.824 |
| CPU reset catcher to sampling pipeline | +59.530 | +0.546 |
| Scaler reset synchronizer | +37.500 | +0.266 |
| SDRAM acknowledgement and response | +2.619 | +7.320 |
| Within CPU | +5.697 | +0.079 |
| Within CP | +2.527 | +0.092 |
| Within PP | +3.139 | +0.152 |
| PP to shared scratch | +2.419 | +0.240 |

Worst recovery, removal and pulse-width margins were +3.086, +0.424
and +0.781 ns. The two tightest clock domains are memory for setup and
HDMI for hold. The raw host reset exception covers the asynchronous
controls of four pulse-catcher registers. DDR and LED first-stage
inputs carry 12 ns maximum delays. The subsequent register paths
remain timed. Scaler input reset release has +37.130 ns recovery and
+0.491 ns removal.

Quartus reported 159 warnings. There were no illegal or unconstrained
clocks. The pinned template still has 4 inputs and 50 outputs without
external delay constraints, including HDMI. These counts also occurred
in 43a. The ignored fitter assignments cover the HDMI clock output
register and PLL options. Four USER_IO pins have disabled output enables.
A passing register timing report alone cannot validate those external
interfaces. Retain the SDRAM board flight assumptions from ADR 0052.

The compact bus suite passed 16 checks, including 125 alignments of a
40 ns reset pulse. The scaler comparison used the actual changed VHDL
stages and original expressions, including all 524,288 clamp inputs on
the red channel, followed by varying filter modes. It checked pixels,
write enables, addresses, luminance, coefficient selection and reset.
It did not exercise a complete HDMI link. The repository test suite passed.

## Measured allocation

The table uses the fitted hierarchy. Parent rows include children.
Resource sharing and logic placement make these figures estimates of
the incremental cost of another instance.

| Hierarchy | Occupied ALMs | Registers | M10Ks | DSPs |
|---|---:|---:|---:|---:|
| Machine | 22,638.0 | 16,407 | 323 | 27 |
| CPU SoC including both DMA lists | 4,041.9 | 2,065 | 35 | 2 |
| CPU | 3,154.7 | 1,256 | 35 | 2 |
| CPU ALU | 398.3 | 0 | 0 | 2 |
| V2 graphics | 13,593.7 | 10,596 | 256 | 24 |
| Graphics controller | 3,346.2 | 2,397 | 0 | 0 |
| CP | 2,756.9 | 2,410 | 66 | 7 |
| PP including adapter | 4,560.7 | 3,488 | 19 | 15 |
| Scratch including TRAM and bands | 1,047.9 | 579 | 144 | 0 |
| Refill | 80.6 | 78 | 2 | 0 |
| Blitter | 487.8 | 481 | 0 | 2 |
| Audio | 3,056.4 | 2,393 | 6 | 1 |
| SDRAM controller and cache | 327.0 | 360 | 9 | 0 |
| MiSTer scaler | 2,933.6 | 4,121 | 42 | 23 |
| Board synchronizers | 4.2 | 10 | 0 | 0 |

## Expansion options

These are proposals. No expansion is compiled into 44a. Use the
occupied figure for early budgeting and fit each increment to measure
routing, timing and resource sharing.

### 1. MMU

The [software migration plan](../../archive/research/compact-mmu-software.md) covers the two privilege levels, kernel entry, mapping, DMA ownership and release checks.

The [kernel allocator](../../archive/adr/0016-memory-layout.md) already
uses 4 KiB pages. The existing CPU address bus carries A[31:0].
Use 4 GiB of virtual addresses per process. The 16 MiB limit applies to
the current main RAM configuration. Store a sparse 1,024-entry directory
and 1,024-entry leaves in protected RAM. Each populated leaf maps up to
4 MiB. The 32-bit entries retain all 20 physical frame bits. See the
[translation contract](../processor/split/protection.md) for the split CPU.

- The [split CPU RAM experiment](../processor/split/integration.md#physical-ram-profiles)
  covers 16 and 32 MiB physical memory. Changing the shipped profile still
  requires a suitable SDRAM module, software validation and a board fit.
  PCM expansion separately requires wider sample addresses and memory ports.
- Put the registered translation step inside the CPU bus master before
  the [shared arbiter](../processor/compact/cons32_dual_cpu_port.sv).
  Preserve all 32 bits through full address decode and fault reporting.
  Reset to identity bypass. Keep the physical RAM cache after translation.
  Budget one lookup edge initially and measure its cost on instruction
  fetch, explicit stack operations, interrupt entry and ordinary loads.
- Use the normal CPU control space for map operations. Keep physical
  MMIO and ROM privileged. A user VA with the same number requires its
  own RAM mapping.
  Distinguishing execute from read needs the fetch type inside the CPU.
  Preserve deferred errors on speculative fetch and the original virtual
  fault address. Drain older writes and flush stale instruction state
  before changing mappings.
- The list engines use the normal bus and physical addresses. DMA buffers
  must be pinned. A physical DMA store can alias a virtually tagged
  prefetch or stack word. Use physical tags or conservative invalidation,
  and handle dirty stack state before allowing DMA. Test aliases, map
  changes during stalls, canceled prefetch, reset, and fault restart.
- Kernel privilege, protected map updates, task switches, shared memory,
  DMA authority and restart semantics are required for process isolation.
  Fit the translation caches and control logic before budgeting on-chip
  resources. No dense on-chip page map is assumed.

### 2. CPU fixed-point arithmetic

Start with signed 16.16 to match [libgfx](../../system/libgfx/fixed.c).
The [ALU](../processor/compact/cons32_alu.sv) has a low-half multiply,
addition, subtraction and arithmetic shifts. The runtime currently
[assembles a full product](../../compiler/runtime/include/cons32_affine.h)
with four halfword multiplies. The PP already has fixed-point affine
support and a distinct unsigned MUL16 operation.

Try a signed upper-half multiply alongside the existing low half. A
single shared 32 by 32 product can feed either result if timing allows.
Define an ALU operation in a versioned extension. Codes 14 and 15 are
reserved in the [current encoding](../../spec/microcode/format-v1.md).
Keep old code unchanged and expose a checked software helper through
firmware and compiler support. A fixed two-step implementation is an
alternative if the wide product lengthens the CPU path. No new external
bus, device wiring or RAM is required by the arithmetic itself.

For a signed product P, return bits 47 through 16. Overflow occurs if
bits 63 through 48 differ from the sign extension of bit 47. Preserve
rounding toward negative infinity and leave the destination untouched
on overflow. A dot product adds the full products before quantization.
For example, raw −1 times 32768 must return −1. Raw 65536 times 65536
must return 65536, even though the low product alone is zero.

Measure the added DSPs and ALMs against the existing two-DSP CPU ALU.
Do not assume a full-width result is free. Run C/RTL lockstep, boundary
and randomized signed products, then measure cycles for matrix composition
and transformed sprites. This is the lowest-risk first prototype.

### 3. Second pixel processor

An additional four-lane [PP](../graphic/compact/vr_pp.sv) at the fitted
instance cost would bring the board to roughly 36,889 occupied ALMs,
393 M10Ks and 75 DSPs. That leaves about 5,021 ALMs, 160 M10Ks and 37
DSPs before scheduling, memory arbitration and placement changes.
Duplicating the whole scratch subsystem too would leave only 16 M10Ks.
Keep one scratch subsystem and one command stream for the first trial.

The [scoreboard](../graphic/compact/cp_score.sv) currently permits one
shading operation. An extra PP needs two independent completion slots.
Keep each PP's 45-bit issue word. A registered dispatcher can alternate
disjoint four-pixel groups of the same draw. Broadcast configuration
exactly once to both engines and issue each row-table fetch once.
Drain both slots at changes of draw, row state, overlapping writes,
blitter hazards, barriers and retirement. Define deterministic error
ordering and stop subsequent issue on a fault. No PP-to-PP link is needed.

The [scratch arbiter](../graphic/compact/vr_scratch.sv) currently has
one PP client plus the blitter. Give the PP pair a registered arbiter
with reply ownership for scratch and managed refill. A second compute
array cannot double the throughput of a shared memory port. Compare
solid fill, textured draws, destination reads and managed misses. Count
cycles per group, memory waits and completed frames, and compare final
pixels and faults with the one-PP run.

At 64 MHz and 60 Hz, one full 1024 × 768 pass has 196,608 four-pixel
groups and only 5.43 graphics clocks per group on average. A perfectly
balanced pair has 10.85 clocks per group per engine, before overdraw,
copying and contention. This budget assumes perfect scheduling. Actual frame rates require
measurement. Prove that the second engine improves the real workloads
before spending the remaining area on duplicated RAM.
