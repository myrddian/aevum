<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0060. Make the MiSTer synthesizer programmable

## Decision

**Accepted for the next MiSTer audio revision.** Keep the twelve GUS PCM voices,
256 KiB sample store, IRQ, filter and stereo mixer. Replace the eight fixed
synthesis voices with one programmable processor. It boots into the eight-voice
factory instrument and can run one guest-supplied instrument in its place.
Both modes leave the PCM engine available.

This amends the synthesis portion of [0012](0012-sound-system.md) and
[0050](0050-mister-compact-v2.md) for MiSTer. The [device](../../spec/devices/synth-dsp-v1.md),
[local ISA](../../spec/isa/synth-dsp-v1.md) and
[program ABI](../../spec/abi/synth-dsp-v1.md) define revision 1 of this processor.
[0059](0059-hardware-canonical-v2.md) still applies. Build 51 remains the
shipping reference. Its sound endpoint has no programmable DSP. Software
must discover the new device before accessing it.

## Reasons

Fixed oscillators dedicate logic to a single instrument. Repeating a short
program across voice contexts lets musicians trade polyphony for more work
per note. At 64 MHz the shortest audio interval allows 1,448 clocks.
Limit programs to 1,280 issues to leave time for parameter updates, pipeline
drain and transfer to the mixer. Refuse oversized programs before playback.

CPU and list writes use ordinary sound MMIO. Uploaded programs have only
local storage and three mix outputs. This bounds execution time, keeps
sample RAM private and lets PCM continue through a synth fault.

## Consequences

Synthesis gains one tick of latency. The kernel must arbitrate ownership,
silence abandoned playback and preserve a committed image between owners.
The factory path must preserve ordered register effects between ticks.
An instrument can define its own parameter meanings within the fixed port.

The [acceptance tests and resource targets](../../spec/abi/synth-dsp-v1.md#development-tools-and-acceptance)
gate deployment. Compare whole audio endpoints, including factory support,
and check timing on the complete board. This decision specifies the design.
It records no new fit, bitstream or emulator support.
