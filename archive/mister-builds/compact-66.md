<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# MiSTer build 66

The board ran the seed 1 image from RTL at `213f208b` with the software
from the build 66 tree. It retains [build 64's SDRAM masks](compact-64.md),
[packed blits](../../fpga/mister/compact-blitter.md), one four-lane PP, the
[64 MHz programmable synth and twelve GUS voices](../../fpga/mister/compact-audio.md) and the
[16 MHz CPU with signed wide multiply](../../fpga/mister/compact-multiply.md). Use the matching
`native-stack-v6.c32u` for `MULH`, `MULW` and `MULQ16`.

## From the RAILBALL hang to the board test

With the newer RAILBALL draw list, build 64 stopped after 53 groups in the
RTL replay. A second TILE group entered `WAIT_TILE` before the first group
released execution. The [PP](../../fpga/graphic/compact/cons32_pp.sv) now holds
`MAP_ADDR` until handoff. An empty map mask also advances through `TILE_ADDR`
so the front end can resume without issuing a memory request.

Build 65 fixed the hang in simulation. Both placements missed setup on
the path from PP surface selection through the shared scratch grant to
input TRAM. Build 66 gives [TRAM and map memory](../../fpga/graphic/compact/vr_scratch.sv)
separate grants from the band store. The band address and direction still
arbitrate the dual-port store. Independent PP band writes and masked TRAM
writes can both commit on the acceptance edge.

The opening and steady-state replays took 2,301,028 and 2,025,072 clocks
respectively on both 65 and 66. All 307,200 pixel indices in each replay
matched the emulator. On the physical board, the shell booted and ran
`RUN RAILBALL`. A 75-second capture sampled 14 rows of both framebuffers.
Grouping same-bank changes within 13 ms and removing duplicate images
gave 869 changes over 28.99 seconds of active countdown intervals, about
30 visible updates per second. This estimate excludes goal pauses. The
game advances its simulation from the refresh counter, so the match clock
alone cannot measure frame rate.

## Full board timing

Quartus Prime Lite 23.1std.1 build 993, Cyclone V 5CSEBA6U23I7, standard
fit, same constraints on both seeds. The [build script](../../fpga/mister/build.ps1) uses
the template's seed 1. Each endpoint counts once per fit across corners.

| Fit | Seed | Worst setup (ns) | Worst hold (ns) | Failing setup endpoints |
| --- | ---: | ---: | ---: | ---: |
| 65 | 1 | −0.501 | +0.069 | 334 |
| 65a | 8 | −0.146 | +0.028 | 37 |
| 66 | 1 | +0.353 | +0.098 | 0 |
| 66a | 8 | +0.015 | +0.102 | 0 |

Seed 1 also passed recovery (+3.808 ns), removal (+0.262 ns) and minimum
pulse width (+0.781 ns). Both fits passed the 145 physical pin checks
with zero virtual pins, the isolation checks and 408 SDRAM pin checks.
All clocks are constrained. The same four input and 50 output ports as
build 64 remain unconstrained on the MiSTer peripherals.

| Seed 1 resource | Used | Available |
| --- | ---: | ---: |
| Required ALMs | 32,073 | 41,910 |
| ALMs occupied in final placement | 35,369 | 41,910 |
| M10Ks | 458 | 553 |
| DSP blocks | 62 | 112 |

The two ALM rows describe the same fit. Quartus accounts for recoverable
packing space in required ALMs. The design has 29,695 fitted registers.

## Reproduce the checks

Run from the repository root with Verilator 5.020 and the compact build
prerequisites. The optional screen accepts regular expressions for source
and destination register names.

```sh
make build/font8x16.bin
sh fpga/test/compact/screen.sh
sh fpga/test/compact/screen.sh --source 'u_control[.]length$' --target 'u_drain[.]position$'
sh fpga/test/compact/bus.sh
```

- [Isolation lint](../../fpga/test/compact/isolation.py) runs in the bus suite.
  It rejects combinational paths from the PP payload to the TRAM write mask,
  row or data. The bus suite also checks queued and empty TILE groups and
  simultaneous independent writes.
- [The path screen](../../fpga/test/compact/screen.py) ranks candidate routes in
  flattened Verilator XML. It treats vectors as whole nets. Its operator
  counts can overstate physical depth and it can miss aliases or procedural
  dependencies. Use it to choose paths to inspect. The screen is advisory.
- After a fit, run the following against a directory containing the fitted
  `CONS32` project. Both scripts put reports in its `output_files` directory.

```sh
quartus_sta -t fpga/mister/report-tram.tcl "$BUILD"
quartus_sta -t fpga/mister/report-guest.tcl "$BUILD"
```

[The TRAM check](../../fpga/mister/report-tram.tcl) fails if any base or request-slot register
can reach a TRAM data or write-enable register in one cycle. It queries
even paths with positive slack. Build 65 exposed both routes. Both 66
fits had zero such paths across 1,088 destination registers. Other PP
arbitration signals still reach the write controls. The report records
at most one example per source group in `tram-check.txt`.

## Deferred CPU timing review

Keep these paths under review before considering 32 MHz. Build 66 retains
the current clocks and CPU behavior. TimeQuest traces the disk sector
buffer through the shared read bus, multiplier and stack spill logic.
Whether any single operation can activate the whole route is unverified.

| Build and source | Destination | Logic levels | Data delay (ns) | Setup slack (ns) |
| --- | --- | ---: | ---: | ---: |
| 65a disk buffer | CPU bus `data[25]` | 23 | 26.331 | +2.626 |
| 66 seed 1 disk buffer | Stack `pending_data[17]` | 25 | 27.118 | +1.761 |
| 66 seed 1 CPU register file | Stack `pending_data[17]` | 20 | 24.712 | +4.191 |

These paths passed at the slow 1100 mV, −40 °C corner. The half-cycle
budget at 16 MHz is 31.25 ns. At 32 MHz it would be 15.625 ns for the same
edge relationship. No 32 MHz fit was run. The [guest report](../../fpga/mister/report-guest.tcl)
includes passing paths in `guest-delay.tsv` and writes the worst cold
paths to `guest-domain.txt` and `guest-cpu.txt`. The failures-only report
would miss all three.
