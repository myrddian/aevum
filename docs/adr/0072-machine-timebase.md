<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0072. Read guest time from one machine timebase on the compact board

## Context

Guest software measures time in 16 MHz edges. `RDCTX 15` and `16` read a 64-bit edge count
([native 5.1](../../spec/isa/native-v5.1.md#clock-context)). The two timers count the same
edges. The kernel arms Timer 1 with `deadline - RDCTX 15`. LIBSND schedules notes and beats
from `TimeEdges64` and then sleeps to absolute deadlines.

[ADR 0066](0066-compact-csc.md) moved the compact CPU and CSC to 32 MHz. The reference
emulator stayed at 16 MHz. On the board, the timers kept 16 MHz by stepping on every second
clock. The CPU kept its own counter, which advanced on every 32 MHz clock and stopped whenever
the CPU was held for a DMA snoop or by the supervisor.

A board simulation with Timer 1 programmed for 16,000 edges measured:

| Case | Timer steps | Simulated time in edges | CPU counter |
|---|---|---|---|
| Idle | 15,999 | 15,999 | 31,998 |
| During a 1,024-word list copy | 15,999 | 15,999 | 31,496 |

The counter ran at twice the timer rate. It also lost a varying count to every DMA snoop.
A sleep to a deadline R counter units away took R timer edges, twice the intended time, so
wakeups came late in proportion to the distance. Robomaze's music, timed this way, fell out
of time from build 67 onwards. Build 66, with a 16 MHz CPU, played correctly.

## Decision

The system device owns one 64-bit timebase. It advances on the timer step, every second
CPU clock while the guest runs, and both timers step with it. The CPU's clock context reads
the timebase instead of its own counter. CPU holds, stalls and the CPU clock rate do not
affect it. It stops with the guest: in reset, parked by the supervisor, halted or faulted.

The timebase runs on the CPU clock rather than a separate clock. All board clocks come from
one PLL on the 50 MHz crystal, so another clock domain would add crossing logic without
improving accuracy.

## Consequences

- Guest time on the board matches the emulator and the specification again: 16 MHz edges,
  and the counter and timers cannot disagree.
- `TimeEdges` measures elapsed time, not CPU work. One edge is two CPU clocks on the board.
  Code that profiled CPU cost with `TimeEdges` reports half the count it did since build 67.
- The kernel's `timer_arm` correction remains 19 or 20 edges, measured on the emulator. On
  the board the same code takes about 10 edges, so Timer 1 may expire up to about 10 edges
  early. The alarm handler finds the deadline not yet reached and re-arms for the remainder.
- The 64-bit counter moves from the CPU to the system device, which drives it to the CPU on a
  new TIME link in the [CSC port contract](../../fpga/mister/csc-ports.csv). The CPU keeps its own count
  only for the earlier profiles and for test traces. A parameter selects the source.
- The emulator is unchanged.

### Verification

`fpga/test/compact/timebase.c` sleeps on Timer 1, idle and during a list copy, and fails
unless `RDCTX 15` advanced by the programmed period plus at most 64 edges.
