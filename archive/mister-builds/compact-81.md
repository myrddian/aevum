<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 81 · Registered PP issue and return paths

**Placement and routing passed. Board timing and device isolation failed.**
Quartus generated an RBF. Keep this image off the board. Compare with
[build 80](compact-80.md).

## Post-route timing

TimeQuest minimum slack across four corners, in ns. Count each failing
endpoint once per check across all corners. Capture clocks group paths
by destination.

| Capture domain | 80 setup | 81 setup | 80 hold | 81 hold | Failing endpoints 80 → 81 |
|---|---:|---:|---:|---:|---:|
| CPU and CSC, 32 MHz | +0.331 | −0.516 | +0.119 | +0.119 | 0 → 12 |
| Graphics and audio, 64 MHz | −0.266 | +0.148 | −0.113 | +0.116 | 6 → 0 |
| SDRAM, 96 MHz | +0.179 | +0.179 | −0.041 | −0.040 | 3 → 3 |

Total failing endpoints rose from nine to 15. Recovery and removal pass.
Only five graphics RTL files differ in the staged HDL and constraints.
Changes to margins elsewhere reflect the new fit. No CPU, audio or
SDRAM RTL or clock settings changed.

## CP and PP

The [receiver](../../fpga/graphic/compact/pp_issue_port.sv) registers the command
and the PP's classification together. The [scoreboard](../../fpga/graphic/compact/cp_score.sv)
reuses credit on a successful retirement. See the
[port contract](../research/machine-review/compact-cp.md#registered-pp-receive-port).

| Register path | Minimum setup (ns) | Minimum hold (ns) |
|---|---:|---:|
| CP → PP receiver | +3.635 | +0.362 |
| Receiver → engine | +2.237 | +0.239 |
| Receiver → indexed output | +3.674 | +0.966 |
| Inside engine → indexed output | +0.748 | +0.207 |
| PP wrapper including receiver → CP | +3.000 | +0.775 |
| Audio endpoint payload → synth bus data | +11.053 | +0.316 |

The direct CP → PP engine and engine → CP register paths from build 80
are absent in both setup and hold at all four corners. The clock still
has a tighter +0.148 ns setup path elsewhere. No timing exception was
added. The separate isolation check still reports the list sequencer
reaching RAM and both file loaders, and private CPU state reaching interrupts.

The first isolation run stopped on a replicated CPU run-enable register.
The [audit](../../fpga/mister/report-isolation.tcl) now compares sorted node IDs and checks
the name of every permitted CPU run register. Both collections contained
the original register and its replica in opposite order. The audit was
rerun on the same fitted database.

## Remaining failures

* **CPU setup.** All 12 endpoints start at the falling-edge
  [dispatch store](../../fpga/processor/compact/cons32_cpu.sv#L161). Ten end
  on bus address bits 24–31 including duplicates of bits 25 and 31.
  Two end on the instruction-cache word-zero bypass registers, at
  −0.019 and −0.020 ns. At slow 100 °C, worst slack is −0.516 ns and
  total negative slack is −4.242 ns. Slow −40 °C also fails at −0.159 ns.
* **SDRAM read hold.** At fast −40 °C DQ[2], DQ[1] and DQ[13] miss by
  40, 16 and 12 ps. The pin audit verified all 128 launch and capture
  edge relationships. Other SDRAM checks pass. Captured data to assembly
  has +2.128 ns setup and +1.169 ns hold.

On the worst CPU path the dispatch RAM output passes through fetch
qualification, redirect and bus command selection to the synchronous
clear of the address register. TimeQuest reports 14 levels and a
15.626 ns falling-to-rising edge relationship. Clock skew costs
1.209 ns and uncertainty costs 0.190 ns, leaving 14.227 ns available.
The path takes 14.743 ns including 9.557 ns of interconnect and 5.186 ns
of cell delay. Check the common dispatch-to-fetch decision before
changing the address registers alone.

## Board resources

Quartus Prime Lite 23.1std.1 build 993, Cyclone V 5CSEBA6U23I7,
standard fit, seed 1, 16 MiB RAM and eight PP groups. As for build 80,
stage [build.ps1](../../fpga/mister/build.ps1) with `-CompactV2 -SplitNative -PpGroups 8`,
use one synthesis worker and four fitter workers. The board pin check passed.

| Resource | 80 | 81 | Capacity | Remaining in 81 |
|---|---:|---:|---:|---:|
| ALMs needed | 40,209 | 39,826 | 41,910 | 2,084 |
| ALMs occupied in placement | 40,710 | 40,635 | 41,910 | 1,275 |
| Registers | 36,983 | 37,357 | | |
| M10Ks | 501 | 501 | 553 | 52 |
| DSP blocks | 70 | 70 | 112 | 42 |
| Physical pins | 145 | 145 | 314 | 169 |
| Virtual pins | 0 | 0 | | |

| Fitted hierarchy | ALMs needed 80 | ALMs needed 81 | Registers 81 | M10Ks 81 | DSPs 81 |
|---|---:|---:|---:|---:|---:|
| Graphics subsystem | 17,624.6 | 17,702.0 | 15,090 | 268 | 27 |
| CP including scoreboard | 2,918.5 | 2,917.9 | 2,656 | 68 | 9 |
| PP including adapter | 7,247.3 | 7,269.5 | 5,898 | 26 | 15 |
| PP engine | 6,089.2 | 6,047.3 | 4,453 | 21 | 14 |
| PP receive port | — | 46.8 | 120 | 0 | 0 |
| CPU | 7,718.5 | 7,547.1 | 4,531 | 61 | 6 |
| CSC | 1,707.3 | 1,737.9 | 1,253 | 12 | 0 |

Parent rows include their children. The receive port had 108 registers
after synthesis and 120 after fitting. The full board needs 383 fewer
ALMs while the graphics hierarchy needs 77.4 more. Packing and replication
can change the counts even in untouched hierarchies.

## Simulation

The [bus regression](../../fpga/test/compact/bus.sh) passed 120 checks in one
run with a single Verilator build worker. The eight-group 640×480 stream
test sustained one four-pixel group per clock within each of ten bands.
The complete test took 128,212 clocks versus 128,188 for 80, including
initialization and the stalled DDR model. No board benchmark was run.
