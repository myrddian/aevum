<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
# Standalone programmable audio endpoint

[Revision 2 contract](../../../spec/devices/synth-dsp-v2.md) ·
[Design decision](../../../docs/adr/0061-audio-dsp-v2.md) ·
[Test runner](../../test/synth/test.sh)

This is a standalone replacement for the eight oscillator instances.
The shipping MiSTer still instantiates the build 51 voices. No RBF is generated here.
The GUS scanner, sample RAM path, final filter and master remain outside this fit.

## Reproduce

From the repository root, run the following with Verilator, Python 3, C17 and C++.

```sh
sh fpga/test/synth/test.sh
sh fpga/test/compact/bus.sh
```

The compact regression needs the normal build/cons32-microasm executable.
It exercises the existing parent and its isolation. The standalone regression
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

## Standalone result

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

## Board estimates

Remove the eight inclusive oscillator rows and add the standalone resource
counts. Leave existing parent overhead and mixer costs in place. Numbers
below exclude future adapter logic, repacking and timing effects.

| Baseline | Original required ALMs | Old voices | Estimated required ALMs | M10Ks | DSPs |
| --- | ---: | ---: | ---: | ---: | ---: |
| 51 | 31,018 | 1,422.6 | 31,992 | 458 | 62 |
| 54 with two pixel processors | 36,445 | 1,458.2 | 37,384 | 477 | 78 |

Before deployment, connect the registered MMIO setup and completion to
the real sound mux, prove related-clock timing and latch all three
contributions at the GUS tick. Replace the old mixer scan. Run a full
board fit with the actual pin assignments. Check combined PCM and synth
audio and the proposed kernel loader on hardware. Build 54 already had
negative setup slack before this change.
