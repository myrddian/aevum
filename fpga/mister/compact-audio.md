<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# MiSTer build 61b · Programmable synthesis and GUS PCM

The build starts at `320f564d` with a single pixel processor and the
existing low-word CPU multiply. It includes the MiSTer framework, SDRAM
controller and the framebuffer path. The experimental wide CPU multiply
and second PP do not contribute to these counts. The build uses Quartus
Prime Lite 23.1std.1 build 993 for the Cyclone V 5CSEBA6U23I7, standard fit,
and the same clock constraints as build 51. Builds 61 and 61a use seed 7.
Build 61b repeats placement and routing on the 61a synthesis database
with seed 8. It uses the same RTL and timing constraints as 61a.

The [audio port](../sound/compact/cons32_audio_endpoint.sv) instantiates
one 64 MHz [synthesis DSP](../sound/synth/README.md) alongside the 16 MHz
[GUS scanner](../sound/compact/gus12.sv). The eight legacy oscillators
are absent from the compact source set. Their register interface still
works through the DSP's factory instrument. Both paths share the original
filter and stereo master. The GUS keeps its twelve PCM channels and its
own SDRAM port. The 64 MHz clock comes from the PLL, with no dependency
on video requests or video reset.

## Fitter results

Required ALMs estimate logic demand after accounting for packing.
Placed ALMs count occupied sites in this particular layout. Compare
either measure consistently. Both board and hierarchy measurements
come from the final fitter report. Hierarchy rows include their children.

| Board resource | 51 | 61 | 61a | 61b | Device |
| --- | ---: | ---: | ---: | ---: | ---: |
| Required ALMs | 31,018 | 31,452 | 31,405 | 31,392 | 41,910 |
| Placed ALMs | 34,319 | 34,806 | 34,771 | 34,822 | 41,910 |
| Registers | 29,635 | 29,301 | 29,246 | 29,378 | |
| Block memory bits | 2,579,316 | 3,275,636 | 3,275,636 | 3,275,636 | 5,662,720 |
| M10Ks | 372 | 458 | 458 | 458 | 553 |
| DSP blocks | 60 | 62 | 62 | 62 | 112 |
| PLLs | 3 | 3 | 3 | 3 | 6 |
| Pins | 145 | 145 | 145 | 145 | 314 |

Build 61b leaves 7,088 physically empty ALM sites. Quartus estimates
10,518 ALMs free after packing. Both figures depend on routing and placement.
The board has 95 unused M10Ks and 50 unused hardware DSP blocks.
The 86 extra M10Ks hold 32,768 delay samples (64 blocks), two wavetable
banks (16), code (2), parameters (2) and state (2). Sample RAM stays in
SDRAM, separate from this delay line.

| Audio, required ALMs | 51 | 61 | 61a | 61b |
| --- | ---: | ---: | ---: | ---: |
| Entire audio endpoint | 2,897.9 | 3,487.3 | 3,528.2 | 3,520.7 |
| Eight voice instances or their programmable replacement | 1,422.6 | 2,253.2 | 2,298.5 | 2,295.5 |
| GUS with mixer | 1,228.3 | 1,135.5 | 1,131.4 | 1,126.9 |
| Mixer within GUS | 396.7 | 301.2 | 310.5 | 312.3 |
| Endpoint logic outside both engines | 247.1 | 98.6 | 98.3 | 98.4 |

The 61b audio endpoint uses 2,076 registers, 92 M10Ks and three DSP
blocks. The programmable engine alone uses 1,172 registers, 86 M10Ks and
two DSP blocks. Its 2,500 ALM target applies to that engine alone.
Other hierarchies can change size when the board is repacked.

## Timing changes

Build 61 routed but failed setup. Across operating corners there were
148 failed checks on the DSP reply and refusal registers, 33 on the event
queue to factory envelope path and two in MiSTer's HDMI scaler. These
counts include repeated checks of the same endpoints at different corners.
The worst setup slacks for those groups were −7.926, −0.750 and −0.088 ns.

Build 61a registers the CPU reply on a rising edge and refreshes the
answer when a tick coincides with the capture. The extra cycle applies
to DSP, factory and RAMP_STATUS accesses. The PCM data port keeps its
original timing. A prefetched event register separates the factory FIFO
from the envelope calculation. The queue still sustains one event per
idle DSP clock. No clock was slowed and no timing exceptions were added.
The scaler RTL was unchanged.

TimeQuest found one remaining setup violation in 61a. At the slow
1,100 mV, 100 °C corner, the 128 MHz SDRAM controller path from
`phase[2]` to the `SDRAM_A[7]` output register has two logic levels
and misses by 0.003 ns. This is an internal register path. The separate
external SDRAM checks passed with at least 1.523 ns of setup slack and
4.306 ns of hold slack.

| Worst board slack in ns | 51 | 61 | 61a | 61b |
| --- | ---: | ---: | ---: | ---: |
| Setup | +0.223 | −7.926 | −0.003 | +0.132 |
| Hold | +0.078 | +0.085 | +0.057 | +0.101 |
| Recovery | +3.483 | +3.569 | +3.048 | +3.156 |
| Removal | +0.387 | +0.376 | +0.398 | +0.423 |
| Minimum pulse width | +0.781 | +0.781 | +0.781 | +0.781 |

Build 61b clears the SDRAM path with zero violations across four corners.
The smallest setup margin is on the 64 MHz PLL output shared by graphics
and synthesis. The lowest hold margin is on the HDMI clock.
The table uses the multicorner worst-case row from `CONS32.sta.rpt`.
The audio report checks setup and hold in all four operating corners.

| Audio path | 61a setup (ns) | 61a hold (ns) | 61b setup (ns) | 61b hold (ns) |
| --- | ---: | ---: | ---: | ---: |
| Entire endpoint | +0.512 | +0.057 | +0.361 | +0.116 |
| Inside synth | +0.512 | +0.057 | +0.361 | +0.116 |
| CPU request to synth | +0.658 | +0.358 | +1.105 | +0.324 |
| Synth to CPU reply | +4.849 | +0.221 | +5.710 | +0.261 |
| Synth to sample capture | +7.263 | +0.243 | +5.463 | +0.284 |

All 408 SDRAM checks in 61b passed. Read setup and hold margins were
at least 1.523 and 4.306 ns. Drive setup and hold margins were at least
4.234 and 5.148 ns.

All 145 physical pin locations passed the board audit, with zero virtual
pins. The isolation report found no forbidden paths. TimeQuest lists zero
unconstrained clocks, four unconstrained inputs and 50 unconstrained
outputs, the same counts as build 51. Timing results cover constrained
paths only.

## Reproduce

Build the guest files from the repository root with the normal host toolchain.

```sh
make build/font8x16.bin build/cons32-microasm build/native-stack-v6.c32u \
    build/kernel.c32n build/shell.img build/system.img build/compact-probe \
    build/libcons32.a build/TONE.DSP build/ECHO.DSP
sh fpga/test/synth/test.sh
sh fpga/test/synth/endpoint.sh
sh fpga/test/compact/bus.sh
sh fpga/test/compact/test.sh
```

The standalone tests check the 1,280-slot schedule, 4,096 modeled samples
and 512 factory ticks against the eight original voices. The integrated
endpoint test compares 128 TONE and 11,300 ECHO stereo samples against
the emulator with all twelve PCM voices playing. It covers live gain,
delay history, warm reset and a FRAME read across a sample boundary.

The CPU bus regression uploads 1,024 words, checks the DSP status and
checks both output channels. The guest boot test uses the standard
simulation shortcuts for RAM clears and adds a test program to a copy
of the disk. The [guest program](../test/compact/probe.c) checks the
kernel probe, reads TONE from disk and plays, edits, stops and drops
it through LIBSND. These are simulation results. No hardware playback
test was performed.

For a board build use a fresh directory, the [pinned framework](README.md)
and the compact flag. Run the audio timing report after compilation.

```powershell
./fpga/mister/build.ps1 -CompactV2 -Template $Template -Build $Build -Quartus $Quartus
& (Join-Path (Split-Path $Quartus) "quartus_sta.exe") -t ./fpga/mister/report-audio.tcl $Build
```

Inspect `output_files/CONS32.fit.rpt`, `CONS32.sta.rpt`, `violations.tsv`,
`audio-paths.tsv`, `isolation.tsv` and `sdram-pins.tsv`. A generated RBF
alone does not establish timing closure.
