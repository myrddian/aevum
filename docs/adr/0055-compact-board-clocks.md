<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0055. Clock the compact CPU directly from the board PLL

## Clock ownership

In run 42b, 329 of 338 failing endpoint checks crossed between the CPU
and the memory or video clocks. The SDRAM controller divided 128 MHz
by eight in a fabric register. The delay through that register and its
clock network affected both directions of multiple unrelated buses.

Use a fourth output of the existing PLL for 16 MHz in the compact
profile. The machine distributes the CPU clock to memory, graphics,
audio and the other bus participants. The controller keeps the
[SDRAM command and pin schedule](0052-sdram-capture.md). Its CPU
clock port changes direction, as does the machine port. The original
profile retains its divider and generated clock constraint.

## Edge schedule

Cold reset asserts on loss of lock. Release it through three CPU
registers. The first memory edge after release sees phase one. With
zero PLL phase offsets the rising CPU edge coincides with phase zero,
the falling edge with phase four. The CPU accepts the memory response
on the rising edge after its falling-edge capture.

Toggle a bit on the falling CPU edge. The graphics port compares that
registered bit with its last sample. A mismatch enables one guest tick
at phase six, one graphics edge after the toggle and one before the
next rising CPU edge. This replaces sampling the clock waveform as data.
No device receives another device's internal phase. The simulation
checks these alignments, including recovery after a video reset.

TimeQuest derives the four PLL clocks and keeps them related. The
compact pin audit requires a 62.5 ns CPU clock. The forwarded SDRAM
clock, pin constraints and CPU-visible memory handshake are unchanged.

## SDRAM reply timing

Run 43a reports memory clock edges 7.812 ns apart and a falling CPU
edge at 31.250 ns. TimeQuest pairs a launch at 31.248 ns with that
capture, allowing 0.002 ns. The memory controller cannot launch a
response on phase four. Both read completion and store acceptance
require an odd phase. Phase three is the latest preceding launch and
phase five is the earliest subsequent launch. Both are one memory
period from capture. Cold reset holds the CPU acknowledgement clear
during initialization.

Constrain only accepted and reply to ack and response with a maximum
delay of 7.812 ns. This rounds the 7.8125 ns period down. Retain
the default hold check. Timing still includes register, routing,
clock skew and uncertainty. PCM reads from the same reply register
remain ordinary 128 MHz paths. The buffered regression checks that
the source pair holds through every even tick and that the falling
CPU clock lands on phase four. Changing either enable or PLL phase
requires reviewing this constraint.
