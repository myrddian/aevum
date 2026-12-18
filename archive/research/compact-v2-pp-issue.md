<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact PP instruction timing, build 47

Build 47 changes only the instruction schedule in
[cons32_pp.sv](../../fpga/graphic/compact/cons32_pp.sv) relative to
[build 46a](compact-v2-input-cache.md). The four SIMD lanes, program
format, cache, CP interface and memory ports stay the same. The engine
still reads the destination band and runs the normal backdrop and face
programs. There is no special case for COPBLIT.

## Instruction schedule

The PP reads both 32-bit slots for PC zero on the launch edge. Each
non-final retirement reads both slots at PC + 1 while the current pair
writes its result. The PC and both slots hold throughout request and
response stalls. A final pair, a fault or an output stall cannot issue
another program fetch. Configuration still takes priority over launch.

With an empty FETCH slot, decode can address both ALU operands. This
makes a normal arithmetic pair take three clocks (decode, evaluate,
retire), down from five. LDU takes four because the uniform RAM needs
a registered address. A nonempty FETCH retains its own operand read
and the later ALU read, including the case where the ALU consumes the
fetch result. REMAP still waits for its table response. The group
launch and result handshake are separate from the instruction counts.

## Verification

The [PP issue regression](../../fpga/test/compact/pp_issue_test.sv)
checks instruction latency, dependent writes, predicates, changing
uniforms, all 16 program positions, restart, paired DST, REMAP, delayed
ready and response, fault handling and reset. All 29 compact bus checks
passed. An additional deterministic comparison ran 16,384 generated
programs of lengths 1 through 16 against the 46a and 47 engines. The
ordered request and result streams matched, including 50,423 requests
and 531 faulted groups.

### Captured frame replay

Verilator 5.020 ran the same captured graphics lists and VRAM images on
the 46a and 47 RTL. Each interval starts after COMMIT and ends
at readiness for retirement. The simulated DDR port adds either zero or
24 clocks before the first beat. The comparison includes no CPU list
preparation, scanout traffic or wait for publication. One frame per
case was measured. Every ordered VRAM write matched in address, byte
enables and data, 101,910 writes per latency setting.

| Capture | 46a clocks | 47 clocks | 46a ms | 47 ms | Reduction |
| --- | ---: | ---: | ---: | ---: | ---: |
| COPBLIT solid | 1,524,176 | 1,169,200 | 23.82 | 18.27 | 23.3% |
| AFTERGLOW opening | 6,732,828 | 6,166,428 | 105.20 | 96.35 | 8.4% |
| AFTERGLOW Velvet | 6,326,700 | 5,653,164 | 98.85 | 88.33 | 10.6% |
| COPBLIT2 wire | 372,712 | 372,712 | 5.82 | 5.82 | 0.0% |

The table uses 64 MHz with zero added latency. With 24 additional clocks
per read, the same four 47 captures took 1,171,696, 6,193,956, 5,683,212
and 778,216 clocks respectively. Each capture saved the same absolute
number of clocks at both latencies. The COPBLIT face program fell from
863,104 to 591,744 clocks. The entire list still exceeds the 60 Hz budget
of about 1,066,667 clocks by 102,533 clocks (1.60 ms). The wireframe uses
no PP instructions. These are RTL timings. Board FPS requires a physical
benchmark.

## Full-board fitting

Quartus Prime Lite 23.1std.1 build 993 targeted the Cyclone V
5CSEBA6U23I7 with the MiSTer framebuffer enabled, standard fit, seed 1,
four workers and the same clocks, framework and non-graphics RTL as 46a.
Both trials used the same mapped design. The guest probe passed. A full
cold boot in simulation initialized SDRAM, loaded the kernel, mounted the
disk, entered the shell and processed `ver`.

| Whole board | 46a | 47 | 47a |
| --- | ---: | ---: | ---: |
| Physical register retiming | On | On | Off |
| ALMs needed | 30,617 | 30,201 | 29,762 |
| Occupied ALMs of 41,910 | 33,922 | 33,489 | 33,025 |
| Unoccupied ALMs | 7,988 | 8,421 | 8,885 |
| Registers | 29,897 | 30,394 | 28,296 |
| M10Ks of 553 | 374 | 374 | 374 |
| DSPs of 112 | 60 | 60 | 60 |
| Physical pins | 145 | 145 | 145 |
| Virtual pins | 0 | 0 | 0 |

| Hierarchy | 46a occupied ALMs | 47 occupied ALMs | 47a occupied ALMs | 47a registers | 47a M10Ks |
| --- | ---: | ---: | ---: | ---: | ---: |
| V2 graphics | 15,430.8 | 14,929.5 | 14,363.2 | 10,016 | 256 |
| CP | 2,749.6 | 2,716.3 | 2,689.9 | 2,350 | 66 |
| PP including wrapper | 4,715.6 | 4,707.7 | 4,516.3 | 2,463 | 19 |
| PP engine alone | 3,968.1 | 3,971.6 | 3,769.8 | 1,802 | 13 |

The rows overlap. The first fit, 47, passed timing at +0.355 ns setup
and +0.102 ns hold. The unchanged isolation test detected two forbidden
paths from the CP walker to the PP and blitter at all four corners for
both setup and hold. The fitter report showed register retiming across
the issue boundary. Build 47a reused 47's synthesis database with
`PHYSICAL_SYNTHESIS_REGISTER_RETIMING` disabled. No timing paths were
excluded. Pre-fit register counts differed by just one between 46a and
47. Fitting and packing account for much of the area difference.

Build 47a passed the unchanged isolation audit with zero forbidden
paths. The report contains 61 connected source and destination pairs,
up from 51 with retiming enabled in 46a. The ten additions originate at
the two native loaders and reach the machine reset consumers and write
enables. Both loaders already hold the machine in reset while programming.
There is no new PP port or direct device data channel.

All 145 board pin assignments and 408 SDRAM pin checks passed. TimeQuest
reported no failing endpoints across the four corners. Minimum slack
was +0.075 ns setup, +0.098 ns hold, +3.336 ns recovery, +0.364 ns removal
and +0.781 ns for minimum pulse width. The tightest setup path is four
logic levels from an SDRAM state register to the SDRAM_A[11] register.
The separate external SDRAM checks have minima of +1.532 ns setup and
+4.299 ns hold.

The compact [build script](../../fpga/mister/build.ps1) applies the
47a fitter setting when staging the pinned template. The measured 47a
fit reused the 47 map. A fresh synthesis and fit may pack differently.
The local 47a RBF has SHA-256
`2e871b90afc2c4f3f8b7c455245830d9e5ee8f48c888f39c5d9b979328710396`.

## Physical MiSTer results on 15 December 2026

The installed 47a RBF matched the local SHA-256. Both builds used the
same board, timing disk, kernel and microcode. Each row compares one run
per build. FPS uses frames published during the trial multiplied by
16,000,000 and divided by elapsed guest ticks. Gains use unrounded rates.

| Trial | 46a FPS | 47a FPS | Gain | 47a frames | 47a blanks | 47a ticks |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| AFTERGLOW, first two cues | 9.05 | 9.97 | 10.1% | 360 | 2,167 | 577,866,506 |
| COPBLIT solid | 29.95 | 32.09 | 7.1% | 180 | 337 | 89,761,544 |
| COPBLIT2 wireframe | 59.75 | 59.75 | 0.0% | 240 | 241 | 64,266,635 |

- `run ab on` published 159 and 201 pictures in its two cues, up from
  148 and 179 on 46a. Copper was enabled in both runs.
- `run meter` needed 337 refresh intervals, down from 361 for the same
  180 frames. It still averaged 1.87 intervals per frame.
- `run wire test 240` took the same 241 intervals on both builds.

All three trials returned exit code 0 and both buffers changed in each
trial. The regular 47a shell booted after testing. 46a remains installed.
