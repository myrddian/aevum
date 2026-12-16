<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# PP64 evolution log

Branch codex/pp64-evolution began at 4abc226d. The first two placements
and original guest timings below apply to that 16 MHz CPU baseline.
Main advanced to 22973e49 during qualification, adopting the 32 MHz board
CPU and CSC in ADR 0066. See the 71b integration section for the merged
configuration.

| Order | Dependency and decision | Evidence needed |
|---|---|---|
| 0 | Verify the reference and capture the unchanged replay | C words versus eight and twelve contexts |
| P0a | Add verification counters and overlap texture address stages | Same list, stalls, atlas and numerical products |
| P0b | Isolate directory indexing and allocation changes | Compare each with P0a, check invalidation and ownership |
| P1a | Define input widths and compare byte and native kernels | Forwarding, boundaries, GRAVITAS and output pressure |
| P1b | Extend compact COPY, then consume ready download bursts | Both channels, abort, transfer sweep and legacy fallback |
| P1c | Reuse resident colour and math data | Staged publication and multipass output |
| P2 | Evaluate packed math and scheduling after hazards and data movement | Scalar equivalence, contention, ownership |
| P3 | Exercise applications and document the measured configuration | Full tests, complete Quartus fit and separate board checks |

The reference has four lanes, eight active group slots, 16 registers per lane, two loop
levels and 256 pairs. See cons32_pp, pp_groups and pp_compute. vr_pp owns four REMAP
tables. CP config streams VTAB and VPAL. RESULT packs 1, 2 or 4 beats. The G2 job
lease protects asynchronous submission, VRAM exports and CPU or DMA download.
The earlier [fit and board results](pp-compute-results.md) apply only to the reference.

## Reproduction

See [ADR 0067](../../adr/0067-pp64-evolution.md) and [twelve data paths](pp-evolution-diagrams.md).
Use the normal repository toolchain, Clang as CC, and a fresh build directory
per revision. Run these commands from the root.

```sh
make test-pp-replay
PP_JITTER=1 PP_CACHE_STUDY=1 make test-pp-replay
PP_CONTEXTS=8 PP_FOLDED=1 make test-pp-replay
PP_CONTEXTS=8 PP_CACHE_STUDY=1 make test-pp-replay
make test-pp-packed
sh fpga/test/compact/bus.sh
sh fpga/test/compact/memory.sh
# For the separate legacy processor, set REF_ROOT to a v6 reference tree.
REF_ROOT=/path/to/v6 sh fpga/test/test.sh
make build/cons32-microasm build/native-stack-v6.c32u build/kernel.c32n build/compact-probe build/system.img build/shell.img
sh fpga/test/compact/private.sh
sh fpga/test/compact/test.sh
make test-gfxcore test-libpp test-libmath test-gravitas test-afterglow
PYTHONPATH=tests/integration python3 -B tests/benchmarks/pp64/run.py
make bench-afterglow
make test
make test-all
```

## P0. Scheduled sampler

Verilator, eight contexts. Each cell gives graphics clocks from dispatch
to completion and 128-byte DDR3 reads. The test drives periodic DDR3
stalls and checks each exported beat against the C device. The two title
cases use GLOW.DAT. Chrome, Velvet and stagger use deterministic synthetic
data and the guest instruction sequences. Stagger inserts another 512 bytes
between consecutive 64 KiB arrays. The last column changes indexing alone
relative to the middle column.

| Workload | 4abc226d | Overlapped | Overlapped and folded |
|---|---:|---:|---:|
| Title dissolve | 648281 / 667 | 424716 / 667 | 424768 / 669 |
| Solid title | 550481 / 436 | 369872 / 436 | 369942 / 440 |
| Signed I4 products | 2550 / 8 | 2362 / 8 | 2362 / 8 |
| Chrome | 6216150 / 186910 | 4549506 / 118716 | 2878365 / 38830 |
| Velvet | 579317 / 512 | 402118 / 512 | 402118 / 512 |
| Staggered Chrome | 3432169 / 42208 | 2936666 / 41555 | 2958116 / 42817 |

The direct sampler saves 34.5% on the title, 26.8% on Chrome and 30.6%
on Velvet. Title retirement is 145152 / 314529 = 0.461 pairs per active
clock and 0.342 per whole replay clock. Chrome reaches 0.156 per active
clock. Velvet reaches 0.527 and the two-pass products reach 0.705.
One W stage limits retirement to one four-lane pair per clock.

### Counter interpretation

C counts expanded logical groups, lanes, non-NOP FETCH, REMAP, individual
sample probes and model refills during the effect walk. The model charges
the backdrop program even when RTL uses a span clear. The model and RTL
can probe in different orders. Use the RTL counters for physical demand.
No performance counters are wired to production clocks or guest registers.

RTL counts W, general and vector execution separately, lane masks, W-stage
REMAP, accepted and blocked demand clocks, CHECK hits and misses, burst
count and bytes, output backpressure, CP dispatch waits, overlapping
shading and stores, and download waits. Idle counts scheduled clocks
without an I launch. REG wait counts a coordinate read holding R.
Dependency wait counts unused sampler opportunities with a free slot and
a next REG held behind a possible writer. Overlapping counters cannot be summed.

For the shipped dissolve the replay counted 580608 lane operations, 80640
requests, 17173 blocked demand clocks, 2684 R conflicts, 81421 hit checks,
667 misses, 85376 refill bytes and 169377 idle issue clocks. The CP spent
318657 clocks waiting on group or blit readiness. Shading and stores
overlapped for 70416 clocks. Output and readback waits were zero.

### Directory study

Cold, read-only fixed traces of the direct sampler. Each row replays
the identical order of sector checks for every variant. Only one property
changes at a time. FIFO replaces by insertion order. Four ways halves the
set count at constant capacity. The two size variants retain two ways.
These are simulated fill counts. This study does not model new contention,
hardware cost, snoops or scratch claims. Live folded RTL can change the
ordering, which explains the small differences from the preceding table.

| Trace | Direct | XOR | FIFO | Four ways | 32 KiB | 128 KiB |
|---|---:|---:|---:|---:|---:|---:|
| Title | 667 | 669 | 669 | 660 | 2225 | 660 |
| Solid | 436 | 440 | 436 | 436 | 1143 | 436 |
| Chrome | 118716 | 38838 | 117231 | 43792 | 205312 | 110453 |
| Velvet | 512 | 512 | 512 | 512 | 986 | 512 |
| Staggered | 41555 | 42853 | 44479 | 45206 | 128933 | 27935 |

## P1. Numerical input

Verilator replays the guest GRAVITAS project, force and drift kernels on
the first Genesis state and original force field. Each run checks 224
exported beats. The script also compares the C memory images directly.

| Eight groups | Program lengths | Dynamic pairs | Logical FETCH | Byte requests | DDR3 bytes | Clocks |
|---|---|---:|---:|---:|---:|---:|
| Byte assembly | 13, 15, 97 | 31904 | 17280 | 17280 | 56320 | 173249 |
| Typed | 10, 15, 83 | 30816 | 16960 | 17280 | 56320 | 198141 |

The seeded backpressure rerun took 179551 and 204312 clocks respectively,
again with 440 reads each. The periodic runs recorded 5070 and 1244
unused scheduled opportunities behind a register producer. The typed
passes use the general sampler, so the lower count excludes those passes.
The twelve-context periodic builds took 172937 and 198141 clocks.

Repeated force work is unchanged. Both paths passed all 1920 force vectors
and 640 resident-state checks. The guest simulator reported the following
complete frame times in microseconds, in scene order. Its cost estimates
omit the serial gather penalty. Do not predict board speed from them.

| Guest | Genesis | Disc | Collision | Singularity | Chaos |
|---|---:|---:|---:|---:|---:|
| bench | 53809 | 54977 | 54129 | 64896 | 66981 |
| wide | 53953 | 51821 | 50976 | 65090 | 67147 |

The I4 consumer uses 576 pairs with TEX16 against 768 for bytes. It takes
4411 clocks with the R9 forwarding check (4410 in the earlier R1 trial)
against 2362. Both need 256 physical requests and eight refills. Signed
byte, signed halfword and word variants take 3779, 4619 and 5926 clocks.
The latter two start at odd byte coordinates and include clipped tails.

## Numerical output and concurrency

Eight groups, 640 × 8 elements, LDX, ADD and RESULT. Each short job
retires 3840 pairs. The 32-bit case needs at least 5120 output clocks.

| Bits | Job clocks | Active clocks | Accepted beats | Backpressured clocks |
|---|---:|---:|---:|---:|
| 8 | 7436 | 3847 | 1280 | 0 |
| 16 | 9108 | 3851 | 2560 | 0 |
| 32 | 13724 | 5135 | 5120 | 0 |
| 32, seeded DDR3 stalls | 14692 | 5135 | 5120 | 0 |

The 8-bit active rate is 0.998 pairs per clock, falling to 0.516 over
the entire job. Word output drops the active rate to 0.748. A stalled
external bus adds 968 clocks in the seeded run. The separate 256-pair
nested-loop job downloads 20478 bytes in 82528 clocks both alone and
with concurrent 640 × 480 scanout. This test includes a 600-clock delay
and polling. The unchanged duration applies to this consumer rate only.

## Fixed-source downloads

Guest simulation. Run `run ppcheck downloads` on the compact image. Each
trial submits the same 512 × 128 byte field, polls, reads a prefix, checks
two sentinels and validates every byte. Finish runs from the ready poll
through the blocking API return. Total also includes submission and polling.
Checks run after timing. Units are 16 MHz edges and decimal MB/s for finish.
The legacy comparison used the same tree with fixed selection forced off
in system/libg2/compute.c. The first CPU trial pays cold setup.

| Bytes | CPU finish | Legacy DMA finish | Fixed DMA finish | CPU total | Fixed total | CPU MB/s | Fixed MB/s |
|---|---:|---:|---:|---:|---:|---:|---:|
| 16 | 2854 | 4787 | 3989 | 48283 | 41169 | 0.090 | 0.064 |
| 64 | 3624 | 8875 | 4520 | 40804 | 41700 | 0.283 | 0.227 |
| 256 | 9252 | 23015 | 11774 | 47038 | 48955 | 0.443 | 0.348 |
| 512 | 16756 | 42366 | 21446 | 54515 | 58627 | 0.489 | 0.382 |
| 1024 | 32369 | 81011 | 41577 | 69550 | 78758 | 0.506 | 0.394 |
| 4096 | 123158 | 338849 | 158796 | 160339 | 195977 | 0.532 | 0.413 |
| 16384 | 487253 | 1429824 | 625505 | 525012 | 662686 | 0.538 | 0.419 |
| 65536 | 1944510 | 5699781 | 2496505 | 1981690 | 2534264 | 0.539 | 0.420 |

There is no crossover on finish time. The calling thread stays occupied
during both blocking paths. These timings do not separate CPU instruction
execution from bus waits. The old sequence fetches one descriptor per
word, the new sequence one per ready burst of up to 16 words, with one
reusable descriptor in memory. A full 64 KiB transfer thus needs at least
1024 descriptor fetches in place of 16384. This remains a software-paced
FIFO. The historical board numbers in the task predate the extension.

## Packed integers

Run `run ppcheck numbers`. The guest computes the expected result one
element at a time, launches a 256-word PP kernel and consumes every
downloaded word. Times in 16 MHz edges include setup, submission,
readback, verification and release on the PP side. The CPU column
only executes the reference loop. Different widths process different
numbers of elements per word. Compare each implementation within a row.

| Width | Kernel pairs | CPU add | Checked PP add | CPU sub | Checked PP sub |
|---|---:|---:|---:|---:|---:|
| I4 | 18 | 121292 | 116830 | 120780 | 106987 |
| I8 | 18 | 71818 | 110256 | 72846 | 122682 |
| I16 | 18 | 47754 | 124636 | 47242 | 108348 |
| I32 | 8 | 35594 | 88826 | 35338 | 85073 |

Two additional kernels return the same 256 I8 words. Isolating each
element with scalar PP shifts and masks takes 17 pairs and 111122 / 109777
ticks for add / subtract. Using four resident VTABs takes 13 pairs and
121543 / 120130 ticks, excluding one-time table generation and upload
of 65762 / 63812 ticks.
The LUT variant saves code but the extra setup and transfer work matters
at this size. Each trial checks identical data with a distinct bias per byte.

The product replay separately covers a 256-entry signed I4 multiply
table. It operates on two nibbles per index. No equivalent packed
multiply throughput is implied by that lookup.

### Candidate hardware

`make test-pp-packed` compares one combinational lane against 92160
independent C17 vectors. The test input is 96 operand bits A, B and C,
two width bits (0, 1, 2 for I4, I8, I16), one signed flag and four
operation bits. The output is 32 bits. The standalone timing harness
adds a single clock pin and registers both sides. No guest encoding
is assigned. There is no predicate effect. Fields are independent,
least significant first. Arithmetic truncates without rounding unless
explicitly clamped. Signed numbers are two's complement.

| Family | Probe op | Meaning |
|---|---|---|
| 0 | 0, 1 | Add and subtract modulo the element range |
| 0 | 2, 3 | Less-than yields an all-ones mask or zero. Select A if C's element high bit is set, B otherwise |
| 1 | 4, 5, 6 | Min, max, absolute value. The most negative signed value wraps to itself |
| 1 | 8, 9 | Add and subtract clamped to the signed or unsigned field range |
| 2 | 10, 11, 12 | Left, logical right and arithmetic right by the unsigned B field. Excess counts leave zeros or sign fill |
| 3 | 13, 14 | Full double-width product, optionally plus C, retaining only low field bits |
| 3 | 15 | Sum full products into one 32-bit accumulator initially C, modulo 2^32 |

Each synthesis family includes earlier families. Op 7 is unused. PACK,
UNPACK and a production instruction pipeline remain open. Test builds
use `quartus_sh -t fpga/test/compact/fit-packed.tcl OUTPUT FAMILY`
with a separate new directory for each experiment.

### Isolated synthesis results

Quartus Prime Lite 23.1std.1 build 993, 5CSEBA6U23I7, 15.625 ns period.
Each build used one real clock pin, 135 virtual data pins and zero M10Ks.
Numbers cover one registered test lane including the harness. They
exclude the PP selector, bypass, predicates, routing and other devices.
Fmax is the smaller reported slow-corner estimate. Slack is in ns.

| Families | ALMs | Registers | DSPs | Setup | Hold | Fmax MHz |
|---|---:|---:|---:|---:|---:|---:|
| 0 | 310 | 111 | 0 | +6.099 | +0.261 | 104.98 |
| 0–1 | 545 | 111 | 0 | +5.699 | +0.211 | 100.75 |
| 0–2 | 1010 | 111 | 0 | +5.545 | +0.238 | 99.21 |
| 0–3 | 1221 | 135 | 14 | +1.436 | +0.235 | 70.48 |

Four literal copies of the last probe would add 56 DSPs to a reference
with only 47 unused. Keep it off the board. Sharing multipliers, pipelining
the reduction or using a signed product table involves different scheduling.
Even the smaller families need a separate integrated fit before adoption.

## Guest examples and integration

- `run gravitas bench` uses portable byte assembly. `run gravitas wide`
  requests native inputs and falls back when bit 4 is absent.
- `run ppcheck fields` uploads two 256-colour palettes and two nonlinear
  curves once. Sixteen presentations alternate full palette changes
  with 16-entry bank updates. A separate managed pass shades horizontal
  edges of the radial field. The animation exercises reuse and publication.
  The replay tests separately check the palette and REMAP hardware.
- `run ppcheck downloads` and `run ppcheck numbers` consume PP results
  in guest RAM. See [the builder](../../../spec/abi/libpp-v1.md) and
  [LIBMATH](../../../spec/abi/libmath-v1.md).
- The shipped AFTERGLOW title already has a favourable layout. Keep it
  unchanged. The conflict trial alone cannot establish a palette or
  table upload bottleneck. Keep existing LUTLIGHT and RAILBALL content.

The three-minute `make bench-afterglow` run in the emulator_2 minimum
configuration recorded 10800 publications in 10800 refreshes with zero
gaps. This is a simulator playback check. The title replay above is the
separate compact Verilator workload. RAILBALL raster play and the LUTLIGHT
motion, pause, resume, exit and 4096-byte table checks passed in the guest.

## Verification status

Before the 71b integration the tree passed `make -j3 test test-all` with Clang in
Ubuntu under WSL, including the desktop checks with dummy SDL audio
and video. The initial parallel run failed at the second boot of the
Lisp workspace. Its fs.read request raced the two-second host boot limit.
Wait for the shell on both boots before reading the saved report. The
isolated workbench test and the full rerun both passed. No guest
filesystem code or production timeout changed.

The compact bus and memory suites and the processor lockstep suite passed.
Directed tests check coordinate producer holds, two-pair LIN reservations,
early independent REG, write precedence, younger faults behind older work,
two loop levels, rejection of a third, partial rows, late replies after
release, DMA direction and cancellation, and atomic palette publication.
The replay compares exported data and addresses under DDR3 backpressure.
For the output experiment the compute portion of the bus suite also ran
with PP_EIGHT and a seeded stall sequence.

The historical [reference build](pp-compute-results.md) used 34764 ALMs
needed, 37469 placed, 33026 registers, 472 M10Ks and 65 DSP blocks.
Its setup and hold margins were +0.043 and +0.075 ns. The branch build
targets 5CSEBA6U23I7 with the same clock constraints. Analysis and
synthesis counted 32001 registers, 3347084 memory bits, 66 DSP blocks,
145 pins and zero virtual pins. Treat these as pre-fit counts.

### Whole-machine fit before the 71b merge

Production eight contexts, direct indexing, retiming disabled, standard
fit, Quartus Prime Lite 23.1std.1 build 993. Use the existing MiSTer
build script with CompactV2 and the pinned template. Seed 1 generated
an RBF and verified all 145 physical pins with zero virtual pins.
**Setup failed. Do not deploy this image.**

| Design | ALMs needed | Placed | Registers | M10K | DSP | Setup ns | Hold ns |
|---|---:|---:|---:|---:|---:|---:|---:|
| ADR 0064 | 34764 | 37469 | 33026 | 472 | 65 | +0.043 | +0.075 |
| Seed 1 | 34989 | 37630 | 33170 | 472 | 66 | −0.244 | +0.111 |
| Seed 2 | 34762 | 37494 | 33032 | 472 | 65 | −0.212 | +0.117 |

For seed 1 the PP including vr_pp used 7596.0 ALMs, 5925 registers, 26
M10Ks and 15 DSPs. The whole-machine change was +225 required ALMs,
+144 registers, unchanged RAM blocks and one additional DSP. Graphics
setup cleared 64 MHz by 0.177 ns at worst. Minimum slow-corner Fmax
estimates were 64.73 MHz graphics, 18.13 MHz CPU, 124.77 MHz memory and
147.49 MHz HDMI. These are static timing estimates. Keep the nominal
64, 16, 128 and 148.54 MHz constraints.

TimeQuest grouped seven failing endpoints. The 16 MHz cold_pipe[2] to
128 MHz SDRAM_A[8] crossing was worst at −0.244 ns (two endpoints,
slow 100 °C). Four SDRAM input-to-reply endpoints reached −0.188 ns
at slow −40 °C, including dq_in[8] to reply[24]. One HDMI scaler
path from o_vcpt_pre2[3] to o_divstart missed by 0.048 ns at slow 100 °C.
The board isolation report passed. The SDRAM report failed its reset
address setup check. Its worst external read setup and hold slacks
were +1.523 and +4.305 ns.
Changing the PP can move unrelated placements. A successful graphics
clock alone cannot qualify the board.

### Placement retry

In a copy of the same synthesis database, change only the project SEED
assignment from 1 to 2. Run quartus_fit, quartus_sta and quartus_asm
on CONS32, followed by the same pin, violation, isolation and SDRAM
reports. This produced another RBF with the same 145 pins and zero
virtual pins. The PP including vr_pp used 7488.2 ALMs, 5913 registers,
26 M10Ks and 15 DSPs. Slow-corner Fmax estimates reached 63.14 MHz
graphics, 17.94 MHz CPU, 127.84 MHz memory and 148.02 MHz HDMI.

Four setup endpoints still failed. Two blitter WAIT_MEM paths to the
HPS SDRAM interface reached −0.212 ns. The scaler o_dir to o_hfrac
path reached −0.024 ns. SDRAM dq_in[8] to low_half[8] missed by 0.010 ns.
All three worst paths occurred at slow −40 °C. Both seeds meet hold.
The second isolation check passed. The SDRAM report flagged captured
data setup at −0.010 ns. External read setup and hold were +1.532 and
+4.299 ns, respectively.
Neither is qualified for deployment. Keep the pinned template, clocks,
timing exceptions, external DDR3 interface and SDRAM design unchanged.

## Remaining work

The branch is a development configuration. It does not include a
hit-under-miss queue, a wider output bank, simultaneous standalone
jobs, new packed opcodes, four-bit floating point or wide local REMAP
ports. A faster wide-input path would need tagged byte gathering without
serialising the whole kernel. A second compute lease needs independent
descriptor lifetime, range tracking, revocation and fault retirement.
The current measurements support keeping the single-token API, byte
fallback, scalar packed macros and CPU download default. The conformance
checks for RAILBALL and LUTLIGHT do not measure whole-application hardware
speed. Full board timing closure and sustained physical throughput remain
open.

## 71b integration

Main introduced [ADR 0066](../../adr/0066-compact-csc.md) with a measured
and separately qualified 32 MHz CPU and CSC. Preserve that upstream clock
and the v7 ABI for the integrated board. The reference emulator retains
its 16 MHz clock. The PP work makes no PLL, memory interface, constraint
or SDRAM controller edits relative to either baseline. Retain the new
CSC and read-ahead tests and the PP DMA cases. Run both GRAVITAS modes
through the standard launch command and preserve the shell and autoboot
checks. The prior [71b fit](../../../fpga/mister/compact-71b.md) required
34919 ALMs, 37609 placed, 33768 registers, 471 M10Ks and 66 DSPs, with
+0.069 ns setup and +0.070 ns hold.

### Guest measurements after the v7 transition

The first integration delivered only 58 publications during the
RAILBALL one-second demo check, twice. The unmodified 22973e49 build
reached 59. LIBGFXCORE now records the last required surface at
program creation. Draw validation and state emission skip trailing
unused slots, unused table ranges and empty low uniform ranges. Scene
overrides still check all three reserved slots. Alias removal still
inspects all eight previously bound views, even those unused by the
new program. The same demo check then reached 59, followed by 216
publications through count-in, dash and shot. No frame limit changed.

| Mixed guest draw | Before CPU ticks | After CPU ticks | Device ticks in both |
|---|---:|---:|---:|
| 640 first | 390497 | 379884 | 110159 |
| 640 second | 301424 | 293075 | 110159 |
| 640 third | 267053 | 254211 | 110159 |
| 1024 first | 401212 | 390696 | 266062 |
| 1024 second | 311760 | 303493 | 266062 |
| 1024 third | 275185 | 266859 | 266062 |

The PP64 benchmark runs the bundled games on a volatile shell image
with V2 graphics. Poll every 200000 guest edges and hash all 640 × 480
indexed bytes in scanline order at publications 5 and 65. Count refreshes
between those two publications. Reuse the same guest binaries on another
simulator with `--guest-build /path/to/main/build`.

| Guest publications 5 to 65 | 22973e49 | New simulator, old guest | New simulator and SDK |
|---|---:|---:|---:|
| RAILBALL refreshes | 61 | 61 | 60 |
| LUTLIGHT refreshes | 120 | 120 | 120 |

All four SHA-256 values match between the two simulators for a fixed
guest. The rebuilt LUTLIGHT also matches. The rebuilt RAILBALL differs
at both points. Its game tick advances by elapsed display frames, so
matching publication numbers need not select the same game state.
The game checks for glyphs, player movement, audio and goals complement
these hashes. No pixel equivalence claim applies to the rebuilt game.

These replace the earlier measurements for current guest binaries. Units
are still 16 MHz reference-emulator ticks. Use the same ready-to-finish
and submission-to-finish intervals. A separate v7 build forcing the
legacy descriptor path provides the comparison.

| Bytes | CPU finish | Legacy DMA finish | Fixed DMA finish | CPU total | Fixed total | CPU MB/s | Fixed MB/s |
|---|---:|---:|---:|---:|---:|---:|---:|
| 16 | 3894 | 5741 | 4943 | 54077 | 46232 | 0.066 | 0.052 |
| 64 | 4494 | 9238 | 5470 | 45039 | 47860 | 0.228 | 0.187 |
| 256 | 10986 | 25860 | 13879 | 51531 | 54424 | 0.373 | 0.295 |
| 512 | 19642 | 45224 | 25091 | 60187 | 66379 | 0.417 | 0.326 |
| 1024 | 36954 | 87736 | 48687 | 77499 | 89232 | 0.443 | 0.337 |
| 4096 | 142672 | 367343 | 183901 | 183217 | 224446 | 0.459 | 0.356 |
| 16384 | 563351 | 1531118 | 728320 | 604589 | 768865 | 0.465 | 0.360 |
| 65536 | 2252106 | 6121534 | 2900811 | 2293443 | 2941356 | 0.466 | 0.361 |

The driver removes 52.6% of the legacy finish time at 64 KiB. CPU
readback still wins on finish time across the entire sweep.

| GRAVITAS frame µs | Genesis | Disc | Collision | Singularity | Chaos |
|---|---:|---:|---:|---:|---:|
| Unmodified 22973e49 | 67582 | 67357 | 66483 | 67293 | 65947 |
| bench | 67748 | 67519 | 66695 | 67484 | 66145 |
| wide | 67940 | 67749 | 66894 | 67705 | 66362 |

Both modes again verified 1920 force vectors and 640 resident states.
The ordinary launcher in the shell, motion and the autoboot image passed.

| Width | CPU add | Checked PP add | CPU sub | Checked PP sub |
|---|---:|---:|---:|---:|
| I4 | 127311 | 142313 | 126190 | 131337 |
| I8 | 78390 | 133804 | 76181 | 151185 |
| I16 | 54229 | 149259 | 52847 | 130621 |
| I32 | 40085 | 107578 | 39829 | 104432 |

The equivalent scalar PP byte sequence took 134670 / 133606 ticks.
The table sequence took 150494 / 150487 with an additional 91833 /
86875 for the initial setup. The CPU reference wins on this small
v7 case when PP costs include setup, download and checking.

The v7 graphics test image took longer to load. Its initial six-step
publication deadline expired after two mixed submissions. The rerun
allows ten steps and checks all three submissions, the original pixels,
refusal counters and exit status at both resolutions.

### Integrated verification

The eight- and twelve-context replay suites passed again, including the
seeded stalls. The eight-context periodic results for title, solid,
products, Chrome, Velvet and stagger reproduced both the old and new
columns above with 22973e49 as the fresh control. The forced legacy
download and normal graphics tests passed. The final SDK playback of
AFTERGLOW again published all 10800 frames in 10800 refreshes.

Compact memory, bus, private CPU and integrated Verilator tests passed.
The integrated run used the first merged RTL and v7 guest build,
before the SDK draw optimisation and CSC address correction. It
checked image downloads, bands, the boot
console, VGA text, shell input and the real guest probe. At guest cycle
52106557 the RAM report counted 14962649 CPU reads and 14026597 hits.
The default smoke test shortens cold clears. It uses a simulated disk.

The separate legacy processor test in `fpga/test/test.sh` expects a
C32U v3 image. On both 22973e49 and the merged tree the v7 assembler
emits C32U v4, which the legacy sound trace loader rejects. Keep the
version check. Use `REF_ROOT` pointing to a separate checkout of
148d29d1 for its C reference and assembler. With this pairing the
legacy tests, including lockstep, passed against the merged RTL.

The final merged code, including the register correction below, passed
`make -k -j3 test test-all` with Clang, Ubuntu WSL and dummy SDL
drivers. This was a full pass in one invocation. Under high host load
the first run hit host deadlines in test-workspace, test-guest-run,
test-developer-workbench and test-workspace-desktop. All four passed
in the full rerun with their original deadlines and assertions.

### Integrated Cyclone V fits before correcting PP address decode

Quartus Prime Lite 23.1std.1 build 993, standard fit on 5CSEBA6U23I7,
CompactV2, eight contexts, direct indexing, unmodified 71b clocks.
The pre-fit report counted 32311 registers, 3338892 memory bits and
67 DSPs. Use the fitted totals below for comparisons.

| Board | ALMs needed | Placed | Registers | M10K | DSP | Setup ns | Hold ns |
|---|---:|---:|---:|---:|---:|---:|---:|
| 71b | 34919 | 37609 | 33768 | 471 | 66 | +0.069 | +0.070 |
| Integrated seed 1 | 35331 | 37774 | 33353 | 471 | 67 | −0.042 | +0.082 |
| Integrated seed 2 | 35274 | 37780 | 33319 | 471 | 66 | +0.050 | +0.087 |

Seed 1 produced an RBF. Pin verification passed for all 145 pins with
zero virtual pins. Device isolation and audio timing passed. The PP
hierarchy used 7633.1 ALMs, 5946 registers, 26 M10Ks and 15 DSPs.
Minimum slow-corner Fmax estimates in MHz were 67.57 graphics, 34.11
CPU, 127.28 memory and 159.77 HDMI. Worst graphics setup was +0.825 ns.
The one failing setup endpoint was the SDRAM capture from dq_in[5] to
reply[21] at slow −40 °C. The SDRAM check failed on that same path.
Worst external read setup and hold were +1.523 and +4.305 ns.
**Do not deploy the seed 1 RBF.**

The placement retry used the same mapped database and seed 2.
The PP hierarchy used 7602.0 ALMs, 5941 registers, 26 M10Ks and
15 DSPs. Minimum slow-corner Fmax estimates in MHz were 65.89
graphics, 34.83 CPU, 129.70 memory and 152.23 HDMI. The smallest
setup margin was on the SDRAM reset address. Graphics reached +0.449 ns.
Pin, isolation, audio, violation and SDRAM reports all passed.
This configuration met timing but still lacked the register route
described below. **It cannot be used as the final board image.**

### PP address routing

The original 71b CSC decode stopped at F005C36C. That omitted all
eight PP job and capability registers even though the graphics endpoint
itself decoded them. Direct endpoint tests and guest software running
in the emulator bypass this decoder. Extend the existing graphics range
through F005C38C, leaving F005C390 and the high-byte alias unmapped.
This corrects reachability without changing arbitration or memory timing.
The CSC test reads all eight words and sends one fixed-source descriptor
through each of the two real list engines. A test responder delays
each graphics reply. Check one select per word, all 16 consecutive
RAM destinations, payloads, snoops, completion and error boundaries.
Both channels passed. The test does not model the bandwidth of SDRAM.
The full bus suite passed after the change. Its CPU microcode now reads
the graphics version, the capability value 31 and the empty FIFO level
through the integrated CSC and real graphics endpoint before provoking
the expected unmapped-address fault at F005C3FC.

On 71b the PP download FIFO holds 16 words. Each CPU pop visits graphics
MMIO, then the CPU copies the block to guest RAM. DMA reads its command
and descriptor through the shared bus and alternates graphics reads and
RAM writes. A list store waits for memory completion and CPU snoop
acceptance. The CPU fast RAM path does not apply to those list transfers.
Neither simulated finish time nor the RAM copy benchmark isolates the
cost of the board's FIFO, memory, CPU and list arbitration. Recheck all
sizes on the same board and clock configuration after any CSC rework.

### Final fit with all eight registers routed

**Corrected seeds 1 and 2 fail timing. Do not deploy either image.**
Use the same board and settings as the preceding 71b fits. Build seed 1
from source and repeat placement, assembly and timing on a separate copy
of its mapping database with only SEED changed to 2. Both copies have
the same CSC decoder as the branch.

| Seed | ALMs needed | Placed | Registers | M10K | DSP | Setup ns | Hold ns |
|---|---:|---:|---:|---:|---:|---:|---:|
| 1 | 34948 | 37604 | 33410 | 471 | 67 | −0.063 | −0.272 |
| 2 | 34994 | 37608 | 33319 | 471 | 66 | −0.476 | −0.026 |

Both fits use 3338892 block memory bits. The PP hierarchy alone
requires 7551.2 / 7603.8 ALMs and 5989 / 5915 registers for seeds
1 / 2, with 26 M10Ks and 15 DSPs each.

Seed 1 has worst 64 MHz setup of +0.554 ns. Minimum slow-corner
Fmax estimates in MHz are 66.35 graphics, 34.53 CPU, 130.79 memory
and 162.05 HDMI. These single-clock estimates cannot characterise
the failing crossings. At slow 100 °C the 32 MHz cold_pipe[2] to
128 MHz SDRAM_A[9] path misses setup by 0.063 ns. Two audio
payload transfers from the CPU clock to the 64 MHz domain fail
hold, worst at payload[8] to synth bus_data[8] by 0.272 ns.
The external read setup and hold margins are +1.523 and +4.305 ns.

Seed 2 has worst 64 MHz setup of +0.682 ns. Minimum slow-corner
Fmax estimates in MHz are 66.92 graphics, 34.91 CPU, 125.25 memory
and 155.40 HDMI. Four reset address paths fail setup, worst at
cold_pipe[2] to SDRAM_A[9] at slow 100 °C. Two capture paths fail
setup, worst at dq_in[2] to low_half[2] by 0.159 ns at slow −40 °C.
Two hold failures in the same corner include phase[0] to dq_in[12].
External read setup and hold are +1.532 and +4.299 ns.

Both corrected builds generated an RBF and passed the 145-pin
check and device isolation. Both failed the full timing and SDRAM
checks. Neither the PP work nor either placement changes the
constraints, the SDRAM reset or the audio endpoint.

### Placement sweep on the routed register map

Keep the integrated 71b source and seed 1 mapping database. Use one
fresh copy per seed and change only SEED in CONS32.qsf. To start a
new build from source, use the compact build option shown below.
Omitting PlacementSeed keeps the template default of 1.

```powershell
.\fpga\mister\build.ps1 -CompactV2 -PlacementSeed 8 -Template $template -Build $fresh
```

Staging for seeds 1, 3, 4, 8 and 12 matched the 107 graphics and core
files in the respective fit directories by SHA-256. The generated
project settings differed only in SEED. The follow-up fits used 471
M10Ks, 3338892 block memory bits and 67 DSPs each. All margins below
are in ns and include all four corners. The 64 MHz column gives the
worst setup slack for the shared graphics clock.

| Seed | ALMs needed | Placed | Registers | Setup | Hold | 64 MHz | Worst setup path |
|---|---:|---:|---:|---:|---:|---:|---|
| 3 | 35025 | 37647 | 33321 | −0.355 | +0.083 | +0.777 | slot_address[12] → SDRAM_nCS |
| 4 | 34934 | 37583 | 33290 | −0.193 | +0.102 | +0.713 | refresh_age[4] → SDRAM_A[9] |
| 8 | 35012 | 37692 | 33302 | −0.113 | +0.036 | +0.357 | refresh_age[6] → SDRAM_A[7] |
| 12 | 34967 | 37610 | 33291 | −2.695 | +0.077 | +0.614 | SDRAM_DQ[5] → dq_in[5] |

| Seed | Graphics MHz | CPU MHz | Memory MHz | HDMI MHz |
|---|---:|---:|---:|---:|
| 3 | 67.35 | 34.74 | 127.62 | 154.06 |
| 4 | 67.06 | 34.72 | 124.92 | 159.44 |
| 8 | 65.50 | 33.03 | 126.18 | 152.79 |
| 12 | 66.62 | 35.53 | 135.96 | 162.55 |

These are minimum slow-corner single-clock Fmax estimates. Seed 12
illustrates the importance of checking the external interface too.
Ten read pins failed setup despite the memory Fmax estimate exceeding
128 MHz. Seed 8 passed hold but also missed setup on the captured data
path from dq_in[1] to low_half[1] by 0.084 ns. All four placements
passed the 145-pin, isolation and audio checks and failed SDRAM setup.
None is a deployment candidate.

### Fitter-only routing targets

The 7.2 ns reset-to-address and captured-data limits are already
tighter than the memory clock period. In separate build copies,
temporarily tighten both `set_max_delay` values during quartus_fit.
For the 7.0 ns trials also give refresh_age to SDRAM_A a 7.35 ns
target. Restore the exact branch cons32.sdc before quartus_sta and
all board checks. Verify its SHA-256 against the source. No timing
exceptions, clock or pin changes carry into qualification.

| Seed | Target ns | ALMs needed / placed | Registers | Setup ns | Hold ns | 64 MHz setup ns | Worst setup |
|---|---:|---:|---:|---:|---:|---:|---|
| 1 | 6.6 | 35072 / 37592 | 33394 | −0.479 | −0.045 | +0.802 | reset → SDRAM_A[9] |
| 8 | 6.8 | 35023 / 37603 | 33399 | −0.648 | +0.067 | +0.663 | reset → SDRAM_A[8] |
| 1 | 7.0 | 35014 / 37592 | 33273 | −0.530 | −0.041 | +0.520 | reset → SDRAM_A[7] |
| 8 | 7.0 | 35024 / 37572 | 33363 | −0.118 | +0.100 | +0.492 | reset → SDRAM_A[7] |

All four used 471 M10Ks and 67 DSPs. Minimum slow-corner estimates
for graphics / CPU / memory / HDMI in MHz were 68.87 / 34.91 / 123.15 /
162.47, 67.38 / 34.02 / 126.47 / 153.82, 66.20 / 33.77 / 128.53 /
155.98 and 66.80 / 35.09 / 126.41 / 148.19 respectively. The tighter
targets alone did not improve the worst setup result. The 7.0 ns
trials included a malformed, ignored location assignment (136021).
TimeQuest confirmed that the fitter placed cold_pipe[2] freely at
FF_X65_Y10_N20 and FF_X62_Y16_N47 respectively.

Repeat the last two trials with the following generated QSF assignment.
The site comes from the unmodified seed 8 fit, where reset to address
had +0.348 ns. Both new sdram-paths.rpt files confirmed this exact FF.

```tcl
set_location_assignment FF_X51_Y10_N14 -to emu|cold_pipe[2]
```

| Seed | ALMs needed / placed | Registers | Setup ns | Hold ns | 64 MHz setup ns | Graphics / CPU / memory / HDMI MHz |
|---|---:|---:|---:|---:|---:|---|
| 1 | 34981 / 37626 | 33266 | −0.903 | −0.015 | +0.317 | 65.33 / 33.34 / 123.90 / 151.77 |
| 8 | 35058 / 37632 | 33392 | −0.299 | +0.058 | +0.212 | 64.88 / 35.07 / 130.36 / 142.23 |

Both used 471 M10Ks and 67 DSPs. Seed 1 missed reset to SDRAM_A[9]
and a PLL reconfiguration hold check. With seed 8, reset to SDRAM_A[9]
missed by 0.029 ns at slow 100 °C. The scaler path from o_v_poly_t.b1[8]
to o_v_poly_pix.b[1] missed by 0.299 ns at slow −40 °C. Captured data
setup reached +0.130 ns. External read setup and hold reached +1.616
and +4.299 ns.

**None of the twelve corrected fits closes board timing.** The nearest
one that passed hold was standard seed 8. All twelve passed 64 MHz
setup. Keep the placement override optional and leave the location
and temporary routing targets out of the board project. Repeat the
board sweep on the integrated memory design before selecting a seed.
The build option passed staging and invalid-input checks. The software
tree passed `make -k -j3 test test-all` with Clang and SDL under WSL.

JTAG enumeration found no hardware. No new board timings, power figures
or physical pixel checks are available. Keep the qualified reference
as the deployment baseline pending hardware verification.
