<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 77 · RAM-based CPU caches

**Placement and routing passed. Timing and device isolation failed.**
Keep this image off the board. Quartus Prime Lite 23.1std.1 build 993,
Cyclone V 5CSEBA6U23I7, seed 1. Use [build.ps1](../../fpga/mister/build.ps1) with
`-CompactV2 -SplitNative -PpGroups 8`. The 16 MiB RAM profile, integrated
MMU, clock targets, constraints, graphics and audio match [76b](compact-76b.md).

## Area

| Measure | 76b estimate before placement | 77 fitted | Capacity |
|---|---:|---:|---:|
| ALMs needed | 46,867 | 39,985 | 41,910 |
| Registers | 37,630 | 36,984 | |
| M10Ks | 489 | 501 | 553 |
| DSP blocks | 70 | 70 | 112 |
| Pins | 145 | 145 | 314 |

Quartus estimates 1,925 ALMs of planning margin. Actual placement uses
40,873 ALMs, leaving 1,037 empty. Parts of 4,188 out of 4,191 LABs are
occupied. Routing and packing constrain any further additions.

| Fitter hierarchy, ALMs needed | 76b estimate | 77 |
|---|---:|---:|
| CPU including both caches | 13,477.5 | 7,406.6 |
| 2 KiB instruction cache | 5,100.7 | 1,002.9 |
| 2 KiB write-back data cache | 2,450.5 | 296.1 |
| MMU | 820.8 | 696.5 |
| CSC | 2,061.7 | 1,876.9 |

The [replacements](../../fpga/processor/split/cache-ram.md) follow the synchronous
metadata RAM design of the [UltraEmbedded reference](../../docs/provenance/sources.md#cpu-cache-reference).
Together the caches use 1,299.0 ALMs. The 6,252.2 ALM reduction is relative
to an unsuccessful fit. A comparison at the same synthesis stage shows
9,242 to 1,858 combinational ALUTs and 3,823 to 714 registers across the
two caches. The data cache counts dirty rows, including simultaneous
invalidation of multiple lanes. The instruction cache retains two ways,
LRU, partial fills, straddling reads and tag-checked invalidation.

## Timing and isolation

Worst slack from CONS32.sta.summary across all four operating conditions.

| Capture domain | Setup (ns) | Hold violation (ns) |
|---|---:|---:|
| CPU/CSC 32 MHz | −17.264 | none |
| SDRAM 96 MHz | −3.709 | none |
| Graphics/audio 64 MHz | −0.614 | −0.275 |

TimeQuest found 6,495 setup and 11 hold endpoints after grouping across
corners. Recovery and removal passed. In violation-groups.tsv, 4,262 setup
endpoints have a worst launch in dirty_rows and 2,150 in host ioctl_index.
Grouping keeps one worst source per failing endpoint. Other paths can
be masked by these two sources.

The worst setup path starts at dirty_rows[4] and ends at CSC copy_data[73].
TimeQuest reports 40 logic levels and 47.769 ns of data delay. The
[CSC](../../fpga/processor/compact/cons32_csc.sv) derives supervisor takeover
from the dirty indication. The [machine](../../fpga/mister/compact/cons32_machine.sv) uses
the reply directly in guest reset. This fans into CPU execution, address
translation, data selection, ALU, fetch cancellation and bus selection.
A separate path from the I-cache tag RAM to the same CSC endpoint has
−9.210 ns slack. The SDRAM input and captured data checks fail at
−3.709 and −2.011 ns respectively.

[Isolation checks](../../fpga/mister/report-isolation.tcl) now recognize the fitted PSX
chip-select register. The report flags 88 check/corner rows across 11
source/destination pairs, including CPU to audio and video, and lists
to memory and loaders. These rows overlap across register collections
and operating conditions. The board pin check passed. The generated
RBF is for analysis only.

First investigate a registered supervisor stop acknowledgement after
the CPU parks and all dirty writes complete. Keep CPU reset and loader
admission behind that acknowledgement. Verify that the final dirty
write survives every warm reset, including an outstanding DMA copy.
The remaining CPU, SDRAM and graphics paths require independent review.

## Verification

Run [bus.sh](../../fpga/test/compact/bus.sh), [private.sh](../../fpga/test/compact/private.sh),
[bank.sh](../../fpga/test/compact/bank.sh) with Intel altera_mf.v and the
[compact simulator](../../fpga/test/compact/test.sh) with --mmu, --fixed and --ram32.
The fixed and RAM32 runs used the stack-v6-mmu image in the test image
directory's native-stack-v6.c32u slot. The 117 bus checks and 17 private
checks passed. The data model tested 50,000 operations at each RAM size.
The Intel library passed 4,096 clocks at each of six bank dimensions.
All 42 protected guest runs passed. The 18 short supervisor workload runs
matched 76b cycle, pipeline, bus and cache counts. A temporary side-by-side
simulation compared 400,000 instruction-cache cycles to 76b.
