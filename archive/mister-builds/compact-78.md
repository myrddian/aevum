<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 78c · Registered supervisor handoff

The [build 77](compact-77.md) path from dirty_rows to CSC copy_data is
gone. The reverse dependency from the host file selector to dirty_rows
is also gone. **The full build fails timing and device isolation. Keep
the RBF off the board.**

## What changed

The [machine](../../fpga/mister/compact/cons32_machine.sv) samples a stop request and parks
both sides of the CPU port together. The [CSC](../../fpga/processor/compact/cons32_csc.sv)
finishes outstanding traffic and cleans the write-back cache. It registers
the grant only when idle and clean. The supervisor samples the grant before
resetting the guest or admitting an upload. A failed write-back retains the
dirty word. The warm handoff takes two extra clocks. Cold reset remains
direct. See the [CSC contract](../../fpga/mister/csc-io.md).

The cached fetch unit no longer drives the sequential continuation logic
on the refill edge. Cache data selection runs in parallel with admission
checks. Indexed microcode DISPATCH takes one extra cycle to register its
table address. Both target and missing-entry flag wait for the same
lookup. Ordinary native dispatch keeps its previous timing.
See [CPU timing](../../fpga/processor/split/integration.md#dispatch-and-refill-timing).

## Post-fit checks

[report-isolation.tcl](../../fpga/mister/report-isolation.tcl) checks both original register
pairs on split builds, even for positive slack. Each pair had a direct path
on 77 and none on 78c for setup and hold at all four operating conditions.
The new fit matched 8 dirty counter registers, 147 copy payload registers
and 16 host selector registers including replicas. Minimum setup slack
from the counter to any destination is +25.718 ns and from the selector
+11.130 ns. The old worst path had 40 logic levels and −17.264 ns slack.

| Worst setup by capture clock | 77 | 78c | 78c failing endpoints |
|---|---:|---:|---:|
| CPU and CSC, 32 MHz | −17.264 ns | −7.056 ns | 3,974 |
| SDRAM, 96 MHz | −3.709 ns | −3.709 ns | 46 |
| Graphics and audio, 64 MHz | −0.614 ns | −0.739 ns | 365 |

Grouping retains the worst path per endpoint across corners. Setup failures
fell from 6,495 to 4,385. Hold failures fell from 11 to zero. Recovery and
removal passed. The audio report and pin check passed.

The critical path now starts at the falling-edge read of data-cache bank 0
and ends at CPU bus addr[30]. It has 20 logic levels and 20.269 ns of data
delay against a half cycle of 15.625 ns before clock and setup adjustments.
At the hot slow corner the corresponding bank 3 path runs through operand
selection, shifting, writeback, branch correction and the speculative fetch
address. The four data banks account for 3,889 worst setup launches. The
native opcode path from NPC through translation and instruction selection
to dispatch RAM still misses by 2.995 ns. The SDRAM DQ input path and
the captured DQ to result path miss by 3.709 and 2.108 ns respectively.

Of the 11 original forbidden device pairs, four remain. The list sequencer
can reach RAM and both file loaders through the probe and memory request
logic. The CPU merge acknowledgement can reach interrupt pending through
DMA completion. These have positive timing slack but fail the architectural
boundary check. They account for 32 check/corner rows.

## Resources and reproduction

Quartus Prime Lite 23.1std.1 build 993, Cyclone V 5CSEBA6U23I7, seed 1,
standard fit, 16 MiB RAM, eight PP groups. Use [build.ps1](../../fpga/mister/build.ps1)
with `-CompactV2 -SplitNative -PpGroups 8`. Build 78 stopped during
synthesis to fix the indexed dispatch fault check. Four-worker synthesis
of 78a hit the internal opt_arm_carry.cpp error. The first manual stage
78b omitted the template build ID. For 78c run the template build_id.tcl
pre-flow, use one worker for quartus_map as in [71b](compact-71b.md),
then restore four for quartus_fit and quartus_asm. Run quartus_sta CONS32
-c CONS32 followed by the normal post-fit scripts. The clocks, seed and
timing constraints are unchanged.

| Full board | 77 | 78c | Capacity |
|---|---:|---:|---:|
| ALMs needed | 39,985 | 40,079 | 41,910 |
| ALMs occupied | 40,873 | 40,906 | 41,910 |
| Registers | 36,984 | 37,172 | |
| M10Ks | 501 | 501 | 553 |
| DSP blocks | 70 | 70 | 112 |
| Pins | 145 | 145 | 314 |
| Virtual pins | 0 | 0 | |

The CPU uses 7,766.6 ALMs including the MMU (760.7), I-cache (1,160.2,
18 M10Ks, 618 registers) and D-cache (259.2, 9 M10Ks, 138 registers).
The CSC uses 1,711.4 ALMs.

## Simulation

[Bus](../../fpga/test/compact/bus.sh) passed 117 checks and [private CPU](../../fpga/test/compact/private.sh)
passed 18 including a valid and a missing indexed dispatch entry.
The [compact simulator](../../fpga/test/compact/test.sh) passed 42 protected
guests. All 18 short supervisor runs matched 77 for cycles and pipeline,
bus and cache counters. A single-clock warm pulse at 16 MiB and held warm
request at 32 MiB completed dirty handoff in 543 and 544 clocks. Intel
RAM simulation passed six bank sizes. A temporary randomized comparison
against 77 matched 400,000 instruction-cache cycles.

The separate [legacy suite](../../fpga/test/test.sh) stopped in the C sound trace
generator before the legacy machine simulation. Running its CPU lockstep
stage separately stopped at the packed C32N v6 image check. Neither result
establishes legacy lockstep equivalence. No board boot was attempted.
