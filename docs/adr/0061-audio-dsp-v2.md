<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
# 0061. Widen the synthesis DSP within a fixed audio deadline

## Decision

The [standalone revision 2](../../spec/devices/synth-dsp-v2.md) amends
[0060](0060-programmable-synthesis.md). Target 2,500 required ALMs including
the factory instrument, MMIO and local memory logic. Retain a single 64 MHz
pipeline and no access to external memory. The 12 PCM voices, sample adapter,
master and shared filter remain outside the replacement. The shipping core
is unchanged until integration, full timing and board validation.

## Reasons

Filter coefficients near the bottom of the audible range benefit from more
precision. A single signed 24 × 24 product fits a Cyclone V multiplier. Reuse
it for adjacent sample interpolation, narrow synthesis, wide filters and
factory volume scaling. Simultaneously selecting a parameter and a state word
makes a filter tap possible in one instruction. Explicitly budget every issue
against the shortest frame, including transitions between programs.

A private circular buffer and two bounded sections add control-rate synthesis
and global stereo effects. Time spent on effects reduces available voice work.
The host compiles routes, allocates notes and supplies timed edits via MMIO.
User code cannot jump, wait on a peer or hold up PCM. This preserves the bus
isolation of [0053](0053-compact-isolation.md).

## Consequences

Revision 1 payloads remain loadable. Larger images need a version-aware loader.
Starting a delay program takes additional silent ticks to erase the last user's
audio. The host must set up an accepted sound transfer one 64 MHz edge before
the 16 MHz completion edge. The standalone tests drive this boundary directly.
A board wrapper must prove that relationship, mixer capture and warm reset.
