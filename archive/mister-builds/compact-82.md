<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 82 · CPU dispatch stages and SDRAM read timing

**Fit passed. Board timing and device isolation failed.** The CPU and
SDRAM meet timing. Keep the generated RBF off the board.

## CPU pipeline

In [build 81](compact-81.md) a missing entry could cancel a fetch and
clear the bus address in the 15.626 ns between opposite edges. Ten
address registers including replicas and two I-cache bypass registers
missed setup. All twelve paths started at the dispatch RAM.

The [dispatch port](../../fpga/processor/compact/cons32_dispatch.sv) splits the
work by when the CPU needs the answer. The native decoder checks the
opcode against a 256-bit copy of the missing flags, written through
the same checked programming port. This lets native admission start
from the rising-edge fetch state. The target lookup runs alongside it.

| Path | First rising edge | Falling edge | Next rising edge | Following rising edge |
|---|---|---|---|---|
| Native | Fetch state available | Read opcode target | Load micro-PC and MIR on admission | Next instruction can already be in flight |
| Indexed micro-DISPATCH | Capture index and overflow | Read indexed entry | Latch target and missing bit | Retire or fault at issuing PC |

Indexed DISPATCH costs one extra clock compared with 81. An invalid
index faults before a missing entry, including on wrap to slot zero.
Only reset and new requests update the split [bus](../../fpga/processor/compact/cons32_cpu_bus.sv)
address. Command and lanes go idle on cancellation. The full 32 address
bits remain available. The [internal contract](../../fpga/processor/split/integration.md#dispatch-and-refill-timing)
adds 49 input bits and 26 output bits inside the CPU. The board and
CPU interfaces have no additional pins.

## Timing and isolation

TimeQuest minimum slack in ns across four corners. Domain rows use
the capture clock. Count each endpoint once across corners.

| Capture domain | 81 setup | 82 setup | 81 hold | 82 hold | Failing endpoints 81 → 82 |
|---|---:|---:|---:|---:|---:|
| CPU and CSC, 32 MHz | −0.516 | +1.490 | +0.119 | +0.098 | 12 → 0 |
| Graphics and audio, 64 MHz | +0.148 | −0.433 | +0.116 | +0.089 | 0 → 180 |
| SDRAM, 96 MHz | +0.179 | +0.013 | −0.040 | +0.111 | 3 → 0 |

All hold, recovery and removal checks passed. The [isolation audit](../../fpga/mister/report-isolation.tcl)
checked 74 dispatch RAM registers against 130 bus and 1,381 I-cache
registers. Neither pair has a direct timed path in any of the eight
setup and hold checks per pair. The worst remaining target RAM setup
slack into the CPU is +7.992 ns. The staged indexed result has +9.806 ns.
From the entire CPU, setup is +2.221 ns to the bus and +2.827 ns to the
I-cache. The worst internal CPU setup path ends at data-cache ready.

The CP and PP engine remain isolated in both directions. CP to the PP
receiver has +4.566 ns setup and +0.215 ns hold. The four existing
isolation failures persist across all corners and both checks. The
sequencer reaches RAM and both file loaders, and the private CPU
reaches the interrupt block. These yield 32 audit rows independently of
timing slack.

## Graphics control

The graphics sources were unchanged from 81. Quartus reported routing
congestion. The hot slow corner has 180 failing endpoints and −19.393 ns
total negative slack. The cold slow corner has 33 of those endpoints,
worst −0.213 ns. All launches come from the captured MMIO beat in
[vr_control](../../fpga/graphic/compact/vr_control.sv#L148).

| Launch bit, including replicas | Unique worst paths |
|---|---:|
| Write data 6 | 129 |
| Address 2 | 30 |
| Address 10 | 21 |

The destinations are 68 palette registers or RAM inputs, 68 CP store
inputs and 44 graphics control endpoints. The worst path goes from write
data through comparison and preliminary refusal logic to the saved
palette RAM write enable, 14 levels and 17.136 ns of data delay. The CP
store path also crosses preliminary refusal and misses by 0.344 ns.

The next boundary to test is between static MMIO decode and local
execution. Capture the target, index, payload, byte enables and static
legality together during the existing issue interval. Keep dynamic busy
and refusal checks at acceptance. Check backpressure, cancellation and
exactly one write per accepted beat before fitting that change.

## SDRAM

Only the 96 MHz forwarded pin clock moved, from 1,139 to 1,302 ps of
PLL shift. The CPU and CSC still run at 32 MHz, graphics and audio at
64 MHz and the memory controller at 96 MHz. The inverted pin clock rises
6.510 ns after the controller. The [pin audit](../../fpga/mister/report-sdram.tcl) checks
the previous beat at +3.906 ns and the new one at +14.323 ns. The
[SDC](../../fpga/mister/cons32.sdc) retains the 2.50–7.50 ns input delay window and the
existing capture edges. Only its timing comment changed for this run.

All 128 read edge relationships passed. DQ[2] read hold moved from
−0.040 to +0.123 ns. DQ[9] setup fell from +0.179 to **+0.013 ns**.
That 13 ps is the smallest SDRAM margin. The 96 MHz domain's worst hold
of +0.111 ns is internal. Recheck the read pins on every new placement.

| SDRAM path | Setup (ns) | Hold (ns) |
|---|---:|---:|
| Read pins | +0.013 | +0.123 |
| Drive pins | +1.930 | +1.875 |
| Command | +2.007 | +1.922 |
| Captured data to assembly | +2.290 | +1.111 |
| Reset address | +2.122 | +0.558 |

## Resources

Quartus Prime Lite 23.1std.1 build 993, Cyclone V 5CSEBA6U23I7,
standard fit, seed 1, one synthesis worker, four fitter workers.
[Build options](../../fpga/mister/build.ps1) were `-CompactV2 -SplitNative -PpGroups 8`
with 16 MiB fitted RAM address range. The fitter used 145 physical
pins and zero virtual pins.

| Board resource | 81 | 82 | Remaining on 82 |
|---|---:|---:|---:|
| ALMs needed | 39,826 | 39,853 | 2,057 |
| ALMs occupied | 40,635 | 40,717 | 1,193 |
| Registers | 37,357 | 37,205 | — |
| M10Ks | 501 | 501 | 52 |
| DSPs | 70 | 70 | 42 |

| Hierarchy | 81 ALMs | 82 ALMs | 82 registers | 82 M10Ks | 82 DSPs |
|---|---:|---:|---:|---:|---:|
| CPU | 7,547.1 | 7,538.9 | 4,495 | 61 | 6 |
| Dispatch unit | Included in CPU | 99.9 | 27 | 2 | 0 |
| CPU bus | 134.9 | 140.1 | 130 | 0 | 0 |
| Fetch | 2,676.6 | 2,628.0 | 1,626 | 18 | 0 |
| CSC | 1,737.9 | 1,748.8 | 1,260 | 12 | 0 |
| SDRAM PHY | 192.3 | 190.4 | 371 | 0 | 0 |

The CPU row includes dispatch, bus and fetch. The dispatch unit uses
two M10Ks for targets and MLAB storage for the 256 missing flags.
Its 26 synthesis registers became 27 after fitting.

## Verification

* [Private CPU](../../fpga/test/compact/private.sh) passed 21 checks, including
  [indexed target, overflow, host hold, missing native entry and idle
  address retention](../../fpga/test/compact/dispatch.svh). A separate Icarus
  sweep reprogrammed the table with two complementary patterns and
  passed 512 native and 2,048 stalled indexed lookups.
* [Compact regression](../../fpga/test/compact/bus.sh) passed 120 checks with
  one Verilator build worker. Both high-memory tests passed, along with
  42 MMU guest runs across the 16 and 32 MiB configurations.
* All 18 fixed workloads matched the unchanged build 80/81 CPU on
  clock counts, native and micro instruction counts, PC, live depth and
  top of stack. Each run set took 238,897 clocks.
* The [pin-level copy test](../../fpga/test/compact/psx_copy_test.sv) passed
  1,024 dependent copies at each simulated response delay of 3.98, 6.00
  and 14.25 ns. Each took 34,184 memory clocks. These are model tests.
* The legacy [machine suite](../../fpga/test/test.sh) stopped at the C sound
  trace generator. Separately the legacy lockstep reader required a
  packed C32N v6 image. Neither run established full C lockstep.
