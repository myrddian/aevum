<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 76b · Integrated CPU MMU

**Placement failed.** Quartus Prime Lite 23.1std.1 build 993, seed 1,
5CSEBA6U23I7. Error 170012 requires 4,737 LABs on a device with 4,191.
Routing, TimeQuest and bitstream generation did not run. No timing
margin or board boot is claimed.

Run [build.ps1](../../fpga/mister/build.ps1) with `-CompactV2 -SplitNative -PpGroups 8`,
the pinned template and a fresh build directory. The CPU and CSC run at
a target of 32 MHz. The same PLL requests 96 MHz SDRAM, 64 MHz graphics
and 25.6 MHz video. This profile selects 16 MiB main RAM and one PP.
See the [control ABI and microcode build](../../fpga/processor/split/mmu.md).

## Board resource budget

| Resource | [71b](compact-71b.md) | 76b | Device capacity | 76b remaining |
|---|---:|---:|---:|---:|
| ALMs needed | 34,919 | 46,867 | 41,910 | −4,957 |
| Registers | 33,768 | 37,630 | | |
| M10Ks | 471 | 489 | 553 | 64 |
| DSP blocks | 66 | 70 | 112 | 42 |
| Pins | 145 | 145 | 314 | 169 |

76b numbers are estimates from placement preparation. Use the Fitter
Resource Usage Summary in CONS32.fit.rpt. The failed fit's short summary
shows zero RAM blocks even though the detailed report has 489 M10Ks.
The LAB shortfall and ALM estimate describe the same packing problem.
Recovering 4,957 ALMs alone would leave no margin for packing or routing.

## Fitter hierarchy

| Inclusive ALMs needed | 71b | 76b |
|---|---:|---:|
| CPU | 2,771.4 | 13,477.5 |
| CSC | 1,115.9 | 2,061.7 |
| SDRAM interface | 375.2 | 531.9 |
| Graphics | 18,248.2 | 17,748.9 |

The CPU includes the following 76b estimates.

| CPU unit | ALMs needed | Logic registers |
|---|---:|---:|
| Instruction cache | 5,100.7 | 2,791 |
| Write-back data cache | 2,450.5 | 1,032 |
| Native execution pipeline | 948.6 | 364 |
| MMU including both TLBs and walker | 820.8 | 1,130 |
| Branch prediction | 810.7 | 775 |

Hierarchy figures come from Fitter Resource Utilization by Entity. They
are estimates before placement and do not sum to the board's required
ALM count. The MMU instance uses zero DSPs and zero block memory bits.
Its parent also contains the context mux, trap state and translation
gates. The board delta includes split execution, both caches, prediction,
the burst CSC and new SDRAM controller. 71b used twelve PP groups.
An isolated MMU delta would require another build of the same CPU.

The first area experiment should target cache metadata. The I-cache
stores its payload in RAM but compares two ways at multiple addresses
including the successor and snoop. Tag and valid arrays use registers.
The D-cache also indexes 512 valid and 512 dirty bits. Measure banked
synchronous metadata with explicit forwarding before trading away cache
capacity. Preserve page-crossing checks and DMA coherence.

## Reproduction notes

* 76 needed explicit generate regions in the split CPU, caches and CSC
  for Quartus parsing. 76a synthesized but the integer PLL rejected video
  at 25.6 MHz. The cache arrays also expanded into discrete registers.
* 76b enables fractional PLL mode and explicitly maps the CSC and D-cache
  word banks to M10Ks. Whole-design synthesis fell from 152,693 to 39,194
  registers before fitter packing. No clock target or timing constraint
  was relaxed. The [bank test](../../fpga/test/compact/bank_test.sv) passed
  4,096 cycles for each of the four bank dimensions using Intel altera_mf.
* The MMU suite passed 21 guest cases per RAM size. The bus suite passed
  115 checks and private.sh passed 17. The same 18 supervisor benchmark
  runs matched pre-control cycle, pipeline, bus and cache counters.
  These measurements exclude translated execution.
