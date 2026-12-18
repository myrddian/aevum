<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# MiSTer build 64 with registered SDRAM masks

Build 64 uses the 64c placement of [63c](../../fpga/mister/compact-blitter.md) with a change
to two SDRAM outputs. It retains one pixel processor, packed blits, the
wide CPU multiply, the programmable audio DSP and twelve GUS voices.
The firmware, kernel and shell disk match build 62 byte for byte.

## Timing fix

The 63c failure was inside the 128 MHz memory controller. State decoding
and command arbitration drove the SDRAM address register for A11. A11
and A12 also select which bytes are masked on each 16-bit write. The
[controller](../../fpga/memory/compact/cons32_sdram.sv) now prepares both bits
on the even phase, between the command decision and the odd-phase pad
launch. It takes row bits 26 and 25 for activation and the inverted byte
enables for the first and second column writes. Power-up masks both
lanes until the first chip-select NOP. There is no extra guest wait,
change to the SDRAM command sequence or change to clock constraints.

The [simulation](../../fpga/test/compact/buffered.sv) checks the upper two pins
every half-cycle against the expected launch values. Run
`sh fpga/test/compact/memory.sh` to cover 21,518 reads and 5,134 writes
in each cache configuration. Both runs passed, along with the cold boot
(`sh fpga/test/compact/test.sh --boot`), compact guest probe, compact
bus suite and `make test`.

## Full board timing

Quartus Prime Lite 23.1std.1 build 993, 5CSEBA6U23I7, standard fit.
The first seed 8 fitter process crashed in placement preparation.
64b retried that mapped database. 64c and 64d changed only the seed
from 8 to 1 and 12 respectively. 64a was a separate build of the same
RTL. The [compact build script](../../fpga/mister/build.ps1) now keeps the pinned
template's seed 1. The SDRAM controller is the only synthesized source
that changed relative to 63c.

| Fit | Seed | Worst setup (ns) | Worst hold (ns) | Limiting failures |
| --- | ---: | ---: | ---: | --- |
| 63c | 8 | −0.117 | +0.103 | Internal SDRAM A11 |
| 64a | 11 | −0.023 | +0.097 | PP memory inputs |
| 64b | 8 | −0.005 | +0.096 | Blitter through bus grant and drain to controller |
| 64c | 1 | +0.140 | +0.094 | None |
| 64d | 12 | −2.480 | +0.062 | SDRAM data inputs and VRAM upload |

64c passed all four timing corners. Recovery, removal and minimum pulse
width slacks were +3.057, +0.416 and +0.781 ns. The worst setup paths to
A11, A12 and the new preparation registers had +2.669, +0.913 and
+2.093 ns respectively. All 145 board pins were assigned, with no
virtual pins. Isolation and all 408 external SDRAM pin checks passed.
As before, four input and 50 output ports are unconstrained. All clocks
have constraints.

| Resource | 64c | Device | Remaining |
| --- | ---: | ---: | ---: |
| Required ALMs | 32,070 | 41,910 | 9,840 |
| Occupied ALM sites | 35,323 | 41,910 | 6,587 |
| M10Ks | 458 | 553 | 95 |
| DSP blocks | 62 | 112 | 50 |

These are two views of the same ALMs. The board uses 29,670 registers.
The fitted memory controller accounts for 285.4 required ALMs, 400
registers and nine M10Ks. The blitter accounts for 1,132 required ALMs,
917 registers, two DSP blocks and zero M10Ks.

## Live RAILBALL test

The MiSTer booted the 64c bitstream as `CONS32_64.rbf` with the matching
kernel, disk and v6 Native.uco. All five installation files including
the MGL passed SHA-256 verification on the card. The guest reached the
shell and `RUN RAILBALL` started an attract match. Framebuffer captures
show the HUD, puck, rink, both teams and changing scores. The game
binary is unchanged from build 62.

The [main loop](../../examples/railball/main.c) runs one match step and
one draw per iteration. [Raster presentation](../../examples/railball/raster.c)
waits for frame publication. To measure gameplay without changing the
binary, decode the five 8 × 16 clock glyphs at (319,21) in the 640 × 480
XRGB8888 output. The two framebuffer bases are 0x31000000 and 0x31400000.
Count each new clock value once, excluding the initial partial interval.
[The match clock](../../examples/railball/match.c) advances every 60
gameplay updates and stops during goal restarts. The [goal logic](../../examples/railball/ball.c)
uses 55 updates per restart and 120 after the winning goal.

Replaying the unchanged match, ball, contact and skating code with zero
controls reproduces a 7–0 Cinder win after 995 gameplay steps. Six
ordinary restarts and one winning restart bring the total to 1,445
iterations per attract loop. Exclude every clock interval containing a
restart when calculating active play. The following rates estimate
published game frames, independent of the TV refresh rate.

| Hardware sample | Updates | Seconds | Updates/s |
| --- | ---: | ---: | ---: |
| Both banks and rink rows, 14 active intervals | 840 | 27.5619 | 30.48 |
| Clock only, 15 active intervals | 900 | 29.5415 | 30.47 |
| One full clock-only attract loop including restarts | 1,445 | 40.5303 | 35.65 |

The clock-only run sampled one bank every 35 ms. The other run sampled
both clocks every 40 ms alongside changing rink rows. Individual intervals
are quantized by sampling. Rates describe the autonomous attract match.
Build 62 was not loaded for a hardware baseline. The [copy replay](../../fpga/mister/compact-blitter.md)
times one command in simulation and cannot establish a hardware FPS speedup.
