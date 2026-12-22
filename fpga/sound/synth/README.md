<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
# Programmable audio endpoint

[Revision 2 contract](../../../spec/devices/synth-dsp-v2.md) ·
[Design decision](../../../archive/adr/0061-audio-dsp-v2.md) ·
[Test runner](../../test/synth/test.sh)

The compact board now instantiates one synthesis DSP. The factory instrument
uses a single stepper for the eight compatible voices. The separate build 51
oscillators remain available to the standalone equivalence tests.

## Compact board

The [audio endpoint](../compact/cons32_audio_endpoint.sv) uses the existing
32 MHz CSC bus and the related 64 MHz PLL clock. No processor receives
a new private interface. Only the GUS uses the sample SDRAM port.
The GUS produces the 44.1 kHz tick independently of CPU stalls. The endpoint
captures three signed 22-bit sums on that edge. The mixer adds them once
after the twelve-channel scan, then runs the existing filter and master.
Captured sums survive a delayed scan start. The output is published on the
following tick. This removes the previous eight-slot mixer walk.

[ADR 0065](../../../archive/adr/0065-factory-scaling.md) gives the factory voices
one shared signed 16-bit by unsigned 8-bit scaler. This isolates the factory
stereo sums from programmable waveform reads. The earlier standalone results
below describe the previous shared product.

The [bus timing](../../../spec/devices/synth-dsp-v2.md#compact-board-adapter)
includes two wait cycles for factory registers, DSP registers and RAMP_STATUS.
The adapter refreshes a response if the sample state changes during setup.
Use [build.ps1](../../mister/build.ps1) with `-CompactV2` for the board.
[Build 61b](../../mister/compact-audio.md) records the full fit. The standalone
fit below excludes GUS, the adapter, the filter and the master.

## Reproduce

From the repository root, run the following with Verilator, Python 3, C17 and C++.

```sh
make build/font8x16.bin build/cons32-microasm build/libcons32.a build/TONE.DSP build/ECHO.DSP
sh fpga/test/synth/test.sh
sh fpga/test/synth/endpoint.sh
sh fpga/test/compact/bus.sh
```

The endpoint test runs both assembled images with twelve active PCM channels,
including a live parameter edit and a delay wrap, and compares every output
pair with the compact emulator. The compact bus regression drives discovery
and an entire program upload through the CPU, including adjacent stores. The standalone regression
drives the new DSP directly. It checks all top-level port widths, the registered
setup cycle, programming and rejection paths, both payload lengths, parameter
batching, arithmetic, table wrap, stereo delay history, missed deadlines,
cancellation and the full 1,280-clock schedule. The C17 model compares 4,096
stereo samples of a 16-voice patch with live edits. The parallel factory
reference uses eight original build 51 voice instances over 512 sample periods.

Run a fresh placement in PowerShell with Quartus Lite 23.1std.1 installed.

```powershell
./fpga/test/synth/fit.ps1 -OutDir D:/CODEX-TEMP/synth-standalone
```

Override -Quartus with the path to the Quartus bin64 directory if needed.
To list timing paths, run quartus_sta -t with the absolute path of
[paths.tcl](../../test/synth/paths.tcl) from the output directory.

## Standalone result before board integration

These measurements use the standalone queue at revision `a577bd12`.
Build 61a also registers the event RAM output before the envelope calculation.
Use the board report for the cost of the integrated version.

Cyclone V 5CSEBA6U23I7, Quartus Prime Lite 23.1std.1 build 993, seed 7,
standard fit with high performance effort, speed optimization and all-path
hold optimization. One 15.625 ns clock. Input and output delays each use
1 ns maximum and zero minimum. Clock uncertainty is derived. No false
or multicycle exceptions. One automatically placed clock pin and 149
virtual data and control pins. The unassigned clock location produces
warning 169085. This configuration is for internal timing and area only.

| Resource | Final fit |
| --- | ---: |
| ALMs required | 2,397 |
| ALMs placed | 2,464 |
| Registers | 1,445 |
| ALMs used for memory, included above | 340 |
| History | 64 M10Ks |
| Even and odd wave banks | 8 + 8 M10Ks |
| Program and state | 2 + 2 M10Ks |
| Default and live parameters | 1 + 1 M10Ks |
| Total | 86 M10Ks, 696,320 logical block RAM bits |
| DSP blocks | 2, one signed 27 × 27 and one unsigned 9 × 9 |

The large multiplier serves user arithmetic, interpolation and factory
scaling. The small one checks schedule cost on the SHAPE setup edge.
Factory waveform generation is a private serial state machine. It shares
one envelope calculation over eight records. A 64-entry event queue holds
writes during the 56-clock scan. At most one accepted transaction arrives
every four clocks. The queue can drain one event per idle clock.

| Corner | Setup slack | Hold slack |
| --- | ---: | ---: |
| Slow 1100 mV 100 °C | +0.581 ns | +0.263 ns |
| Slow 1100 mV −40 °C | +0.418 ns | +0.115 ns |
| Fast 1100 mV 100 °C | +7.411 ns | +0.138 ns |
| Fast 1100 mV −40 °C | +8.875 ns | +0.118 ns |

There were zero unconstrained clocks and I/O paths. The longest setup path
ran from the queued factory update read address to the envelope store.
The earlier combinational bus version used 2,363 required ALMs and missed
setup by 6.400 ns and hold by 0.251 ns. Capturing the payload and shape
check on the preceding edge isolates that check from factory writes.

## Pre-integration board estimates

Remove the eight inclusive oscillator rows and add the standalone resource
counts. Leave existing parent overhead and mixer costs in place. Numbers
below exclude future adapter logic, repacking and timing effects.

| Baseline | Original required ALMs | Old voices | Estimated required ALMs | M10Ks | DSPs |
| --- | ---: | ---: | ---: | ---: | ---: |
| 51 | 31,018 | 1,422.6 | 31,992 | 458 | 62 |
| 54 with two pixel processors | 36,445 | 1,458.2 | 37,384 | 477 | 78 |

The board comparison uses the single-PP main branch. Build 54 is a separate
experiment that already had negative setup slack before this change.
