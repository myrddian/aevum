<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 71b · CSC and SDRAM read-ahead

The 32 MHz CPU spent six clocks per copied word just getting two transactions
through [build 70](compact-70.md). Starting main RAM service at acceptance reduces
that to two. A separate 16-byte read-ahead buffer overlaps the next source read
with the current copy. The CPU, CSC, graphics and SDRAM clocks are unchanged.

## Bus changes

- The [CSC](../../fpga/processor/compact/cons32_csc.sv) reads the shared 8 KiB physical
  cache on the falling edge. The idle port already has a registered CPU address.
  An aligned, enabled RAM read miss or store can start on the accepting rising
  edge. The full address is checked before selecting RAM. List traffic and
  continuation requests use the latched route. The reply stays registered.
- The [SDRAM controller](../../fpga/memory/compact/cons32_sdram.sv) recognizes adjacent
  word reads and fetches ahead opportunistically. The board enables four words.
  Only a matching head can satisfy a read. A store in the same 2 KiB stripe
  discards the stream, including for byte writes. The stream stops at the stripe
  boundary. ROM, MMIO and PCM cannot train it. A pending PCM operation or guest
  memory demand takes priority over a new speculative transfer.
- The controller runs at 128 MHz and drives 16-bit pins at 64 MHz. A trained
  copy can take nine 32 MHz clocks per 32-bit word. The read occupies ten pin
  clocks and the write eight. Refresh, cold starts and software add to this.
- Build 71 passed ordinary timing but failed isolation. Its live list request
  fed the CPU grant, memory request and boot completion. Build 71b samples list
  priority with each hit. A registered continuation credit keeps the same grant
  schedule without that combinational path. No timing exception was added.

## OFFSET results

Each row times four 64 KiB copies with a 64 KiB separation. Values are medians
of three runs, counting payload once. 71b replays the 70Regs disk, kernel and
microcode in the integrated RTL. The older 16 MHz board used its own guest ABI.
The last column is a throughput estimate pending a new board measurement.

| Operation | 16 MHz board clocks/word | 70Regs board clocks/word | 71b RTL clocks/word | 71b MB/s |
|---|---:|---:|---:|---:|
| memcpy | 11.726 | 20.696 | 10.621 | 12.05 |
| MOVEW | 11.663 | 20.643 | 10.547 | 12.14 |
| Polled DMA | 24.182 | 27.309 | 20.763 | 6.16 |

This predicts 1.96 times the 70Regs MOVEW throughput. At 68 KiB separation,
MOVEW took 10.559 clocks per word. The 1 KiB working set at that spacing fit
in cache and took 9.843. Polled DMA includes list programming and CPU polling.
All 36 timing values across the four configurations and three operations
were identical before and after registering continuation credit.

A second replay with the updated v7 microcode and the same 70Regs disk
and kernel also passed. MOVEW took 691,303 clocks for 65,536 words at the
median, or 10.548 clocks per word. Both measurements are from RTL.
The updated microcode forms local addresses for STL and LEAL in one step.

## DMA under CPU load

The [old 16-edge policy](../research/sequencer-pair.md) covered list
instruction fetch priority. The [current bus](../../fpga/mister/csc-io.md) reserves a drain turn
for pending lists and rotates ownership between banks. One transaction can
occupy the port for more than 16 clocks. There is no hard real-time guarantee.

With a 64 KiB CPU MOVEW and one or two simultaneous 16 KiB COPY lists, the
integrated test verified all destination words. Wait begins when the next word
is eligible. Grant spacing also includes the previous transfer.

| Requesters | Grants | Mean grant spacing | Max spacing | Max wait, CPU clocks |
|---|---:|---:|---:|---:|
| One list | 8,200 | 14.52 | 20 | 11 |
| Two lists combined | 16,400 | 14.87 | 22 | 13 |
| Each list under contention | 8,200 | 29.73 | 40 | 30 |

## Verification

Run [the compact bus suite](../../fpga/test/compact/bus.sh) for the full-width address
aliases, cancellation, DMA snoops, continuation priority and SDRAM data.
The [read-ahead test](../../fpga/test/compact/prefetch_test.sv) observed 32 FIFO hits,
31 concurrent refills, and checked partial writes, ROM, stripe limits and PCM.
The [MMU software plan](../research/compact-mmu-software.md) retains a
physical bus and places translation inside the CPU. This build uses flat addresses.

The [private register suite](../../fpga/test/compact/private.sh) passed with the
updated firmware, including interrupts at depth 64 and faults during SAVE.
A separate integrated RTL boot with the rebuilt kernel, shell disk and
microcode reached the prompt and processed `ver` through the input FIFO.
Kernel and shell both reported 0.1.0+3. This checks the shell path in
simulation. It does not qualify physical SDRAM or HDMI.

## Software at the reference clock

[The demo rate test](../../tests/integration/gui/demo_rates.py) measures a 16 MHz
emulated guest at 60 Hz with 64 KiB input TRAM. It cannot measure the CSC.
The [earlier results](../research/gui-demo-rates-2026-12-13.md) provide
a software comparison. The disk and ABI changed together.

| Workload | Earlier guest | v7 | Required |
|---|---:|---:|---:|
| Maze 3D, refreshes for 32 moves | 107 | 129 | at most 140 |
| Robo Maze, flips in 600 refreshes | 283 | 264 | at least 250 |
| Robo Maze, decisions in 600 refreshes | 83 | 76 | at least 75 |
| TUNNEL, flips in 600 refreshes | 600 | 600 | 600 |
| AV workers, flips in 1,800 refreshes | 1,490 | 1,418 | at least 1,350 |

Maze polls once per move. Robo Maze handles the single forward probe directly.
AV reuses the 32 positions of its repeating animation, and the Lisp runtime
checks DEVICE-CALL before unrelated control operations. The desktop must return
within the existing five seconds. The first Lisp prompt can take up to one
additional second while the application loads COMP.B2. The frame counts,
image hashes, sound test and worker shutdown checks are unchanged.

## Fit and timing

Quartus Prime Lite 23.1std.1 build 993, 5CSEBA6U23I7, seed 1, one four-lane PP
with 12 execution groups. Use [build.ps1](../../fpga/mister/build.ps1) with -CompactV2 -PpGroups 12.
On this host four-worker synthesis stopped in opt_arm_carry.cpp. For the measured
build a fresh stage used NUM_PARALLEL_PROCESSORS 1 during quartus_map, restored
4 for quartus_fit, then ran quartus_asm and quartus_sta. The RTL and timing
constraints stayed the same. A fresh staging from the integration branch matched
all 109 board source, configuration and font files byte for byte.

| Resource | 70, 12 groups | 71b | Change | Free |
|---|---:|---:|---:|---:|
| Required ALMs | 34,592 | 34,919 | +327 | 6,991 |
| Occupied ALMs | 37,402 | 37,609 | +207 | 4,301 |
| Registers | 33,564 | 33,768 | +204 | |
| M10Ks | 471 | 471 | 0 | 82 |
| DSP blocks | 67 | 66 | −1 | 46 |
| Pins | 145 | 145 | 0 | 169 |

Required and occupied ALMs are alternate views of the same fit. Free required
ALMs are a planning estimate. Routing and packing can limit the next addition.

All 196 summary rows across slow and fast models at −40 °C and 100 °C had
zero total negative slack. Minimum positive margins in nanoseconds were
0.069 setup, 0.070 hold, 2.706 recovery, 0.263 removal and 0.781 minimum pulse
width. Setup was limited by the 128 MHz SDRAM capture from dq_in[8] to
low_half[8], with no combinational levels. Recheck after each fit.
As in [build 70](compact-70.md), TimeQuest reported zero unconstrained clocks,
four unconstrained input ports and 50 unconstrained output ports on the
MiSTer wrapper. The timing margins apply to constrained paths.

Board pin, guest, violation, SDRAM, TRAM, audio and isolation reports passed.
Audio setup and hold were at least +0.965 and +0.120 ns. No direct wave RAM
to factory accumulator path was present at any corner.
The [isolation audit](../../fpga/mister/report-isolation.tcl) is a separate release check.
A timing pass alone did not expose the original build 71 coupling.
