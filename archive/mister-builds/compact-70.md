<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Build 70 · PP64 and factory synthesis timing

These fits use PP64 main 75af49f8dd73831bdfd6236fc56a685be7ef551a with the local
[CSC, private register file and v7 software](compact-69.md). CPU and CSC run at
32 MHz, graphics and synthesis at 64 MHz, and the SDRAM controller at 128 MHz.
The CPU-local cache experiments are excluded. The shared 8 KiB CSC cache remains.

See [build 71b](compact-71b.md) for the subsequent CSC changes and MOVEW results.

## Fix

All eight 69b setup misses began at odd_wave RAM and ended in the factory
right sum at 64 MHz. Sharing a multiplier between interpolation and the
serial factory scan left a physical route between mutually exclusive modes.
The worst slack was −0.300 ns at slow −40 °C. [ADR 0065](../adr/0065-factory-scaling.md)
gives the eight voices one narrow scaler. The programmable DSP still uses its
wide product. No extra sample delay, bus pins or timing exceptions were added.

The [audio report](../../fpga/mister/report-audio.tcl) checks for direct wave RAM to factory sum
paths as well as related-clock timing. It detects the original route in 69b.
Both new fits have zero such paths across four corners. The [isolation report](../../fpga/mister/report-isolation.tcl)
checks the explicit private CPU collection against all CPU registers except
cpu_run and any verified fitter copies of that signal. The 12-group fit has
one cpu_run duplicate. The build script also rejects populated timing violation
reports even if the Quartus compile command itself succeeds.

## Fitted results

Quartus Prime Lite 23.1std.1 build 993, Cyclone V 5CSEBA6U23I7, seed 1,
standard fit with the PP64 SDRAM constraints. Group count is PP execution context
capacity. Both variants use a single four-lane processor.

| Measurement | 70, 12 groups | 70a, 8 groups (default) |
|---|---:|---:|
| Required ALMs of 41,910 | 34,592 | 34,607 |
| Occupied ALMs | 37,402 | 37,384 |
| Registers | 33,564 | 32,945 |
| M10Ks of 553 | 471 | 471 |
| DSP blocks of 112 | 67 | 66 |
| Synth ALMs | 2,234.4 | 2,251.5 |
| Synth M10Ks / DSP blocks | 86 / 3 | 86 / 3 |
| Worst board setup / hold, ns | +0.030 / +0.073 | +0.018 / +0.092 |
| Recovery / removal, ns | +2.621 / +0.407 | +3.297 / +0.361 |
| Guest setup / hold, ns | +1.418 / +0.118 | +1.036 / +0.115 |
| Guest Fmax, MHz | 35.19 | 34.27 |
| Synth internal setup / hold, ns | +1.508 / +0.116 | +1.772 / +0.117 |
| Audio endpoint setup / hold, ns | +0.647 / +0.116 | +1.337 / +0.117 |

All constrained board checks passed with 145 physical and zero virtual pins.
Both builds retain four unconstrained input ports and 50 unconstrained output ports.
No clocks are unconstrained. The limiting setup clock on both fits is the
128 MHz memory domain at slow 100 °C. The 12-group fit is limited by the SDRAM
reset-to-address route. The eight-group fit is limited by the captured data route.
Both paths have a 7.2 ns routing budget. The positive margins are narrow.
Recheck after any new placement. The standalone synth at 64 MHz used 2,360 ALMs,
1,469 registers, 86 M10Ks and three DSPs, with +1.285 ns setup and +0.119 ns hold.
The extra DSP block in the synth is the cost of the separate factory scaler.
The board comparison with 69b also includes the PP64 update.

## Verification

- The endpoint fixture now uses the 32/64/128 MHz clock ratios. The earlier fixture
  drove a 16 MHz bus, causing a stereo mismatch at frame 3. Check the DSP phase,
  725 or 726 CPU edges between ticks and the four-edge FRAME reply when a tick
  coincides with capture after warm reset.
- Both assembled patches matched the emulator across 128 and 11,300 stereo frames
  with twelve PCM voices active. The standalone tests matched 4,096 programmable
  samples and 512 factory frames against eight parallel voices. A full-width
  reference checks the signed result at every factory scaling step.
- The compact bus suite passed, including continuous PCM during graphics stalls,
  CPU programming of the DSP, independent reset and both DMA lists. The eight-group
  integrated Verilator run reached ver at 31,899,331 guest clocks and passed
  /BIN/PROBE at 69,394,539 with the matching v7 kernel and v4 microcode. This test
  preloads the kernel and shortens initial RAM clears. No physical boot was performed.
- Reproduce using [the audio tests](../../fpga/sound/synth/README.md) and
  [the compact build](../../fpga/mister/build.ps1) with -CompactV2 -PpGroups 8 or 12.
  Inspect the per-corner audio, SDRAM, TRAM, violation, pin and isolation reports.
