<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Windows laptop performance with Robo Maze

On a Core Ultra 7 155H running Windows on the Balanced power plan, the Windows
desktop held 60 Hz during a five-second Robo Maze gameplay sample after
profile-guided compilation and a switch to SDL software rendering.
This is a short comparison on one laptop. The [one-minute real-time
target](../adr/0025-emulator-realtime.md) needs longer runs on additional workloads.

## Measurements

All runs used the Windows port based on `8ff82c5a`, Odin dev-2026-06, SDL 2.0.16,
a native window, the default V1 graphics configuration and a volatile system disk.
The baseline used MSVC 19.42 with /O2. The optimized CPU and memory translation
unit used Clang 21.1.8 with -O3 and a branch profile from the Robo-Soccer and
graphics panel benchmarks. Both builds used MSVC for the devices.

A temporary instrumented desktop recorded elapsed work from input polling
through presentation and audio queuing, excluding the frame pacer's wait.
It entered `run robomaze` at shell frame 240. It waited for NEW GAME, showed
the title for 180 frames, pressed N, selected slot 1 when the picker was ready,
and pressed Space 15 frames after PAUSED appeared. The board reported
AUTONOMOUS and advancing ticks. Each row measures the next 300 frames.
New Game chooses a seed, so the route and number of pilot turns can vary.
The 99th percentile is the 297th of the 300 sorted durations.

| Windows build and SDL renderer | Mean work | p99 | Worst | Over 16.67 ms | Presented frames/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| MSVC, Direct3D | 16.23 ms | 26.86 ms | 28.09 ms | 178 | 57.83 |
| Profiled Clang, Direct3D | 9.04 ms | 12.51 ms | 14.99 ms | 0 | 59.95 |
| Profiled Clang, software | 7.17 ms | 10.31 ms | 11.31 ms | 0 | 59.96 |
| Profiled Clang, software, fast boot | 7.64 ms | 12.43 ms | 13.93 ms | 0 | 59.97 |

The first 120 guest frames took 1.986 seconds with normal pacing and 0.456
seconds with fast boot, measured from frame-loop entry. The first frame
took 61.13 ms in the baseline and 21.96 ms in the final run. This initial
hitch still exceeds a 60 Hz frame budget. The title's HOST_MAX_CPU reports
the slowest complete frame per 60-frame window. A 53 ms frame corresponds to
about 5 MHz even when surrounding frames run comfortably within budget.

Fast boot ends before starting the game. The 16 MHz guest clock still sets
the pace of loading a new floor and processing pilot decisions during play.

## All-Clang and AVX2 comparison

For the second experiment, all builds replayed one snapshot taken after
pressing Space on seed 166866280. Each replay used SDL software rendering,
60 warmup frames and 300 timed frames. Three rounds rotated the order so
every variant ran first, second and third once. The table shows the median
of the three run means, the median of their 99th percentiles and the total
count of frames over budget. The baseline here is the optimized Windows
build with a Clang CPU and MSVC devices.

| C emulator build | Mean work | p99 | Over 16.67 ms | Frames/s |
| --- | ---: | ---: | ---: | ---: |
| Clang CPU and MSVC devices | 8.75 ms | 12.27 ms | 1 of 900 | 60.01 |
| Clang for all C sources, generic x64 | 8.62 ms | 11.65 ms | 0 of 900 | 59.96 |
| Clang for all C sources, AVX2 | 8.26 ms | 11.89 ms | 0 of 900 | 59.99 |

All builds used the same CPU profile. Clang compiled the 35 CPU and memory
sources together and each of the 76 device sources separately in the AVX2
build. The final framebuffer and machine snapshot matched byte for byte at
42 pilot ticks. The AVX2 build reduced average work by about 6% relative to
the mixed compiler build. The ranges overlap across runs, so treat this
as a modest gain specific to this laptop. Normal playback stays at 60 Hz.
