<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0065 · Separate factory scaling from wavetable interpolation

This amends the factory multiplier sharing decision in [ADR 0061](0061-audio-dsp-v2.md).
The public synthesis interface, user instruction timing and audio deadlines stay unchanged.

Build 69b had eight failing setup endpoints at 64 MHz. The longest ran from odd_wave
through the mode selector and shared product to the factory right sum, with −0.300 ns
slack. The two modes never use this route together, but the shared hardware connects
them. Keep the path timed and separate the arithmetic inside cons32_synth.

The programmable engine retains the 24 × 24 multiplier for user arithmetic and interpolation.
One narrow product serves all eight factory voices. Its operands are a signed 16-bit
sample and an unsigned 8-bit gain. Zero-extend the gain before signed multiplication.
The result fits in 24 signed bits even at −32768 × 255. Keep bits 23 through 8 at
each existing scaling edge. Preserve the 56-clock scan, event queue and stereo publication.

This can cost an extra DSP block. Check factory equivalence, user synthesis, integrated
audio and the constrained board timing on the same target. No new clocks, timing
exceptions, RAM copies or interface pins are required.
