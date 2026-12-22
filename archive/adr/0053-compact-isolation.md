<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# 0053. Keep compact board backpressure local to the addressed device

## Decision

Amend the pause and completion rules in [ADR 0050](0050-mister-compact-v2.md).
Using video initialization as a machine reset made a graphics signal
control audio, I/O and memory. Using video backpressure as a CPU hold
also required storage for a completed PCM access during a video stall.

The machine owns reset. The graphics port receives it. The video
initialized bit passes through two rising CPU edges to release a one-time
boot hold. Only a new machine reset rearms the hold. Rename the SoC's
one-bit input to `boot_hold`. Keep DMA ownership inside the SoC. The SoC
exports the shared bus enable instead of master identity. It has 87
input and 78 output bits. Devices do not decode CPU execution phases.

Remove the video port's `pause_guest` output and list owner input. Its 142 input and 231
output bits include DDR and scaler signals. On the graphics edge after
the falling CPU edge, a stalled video access withholds READY. The CPU
or DMA list retains the beat. Other devices keep their clocks and can
finish outstanding work. There is no global video pause. Frame processing
can wait for an output buffer without stopping unrelated guest work.

The machine registers otherwise unclaimed F0 bank requests on the first
CPU edge. Graphics owns the detailed decode. An unclaimed request falls
back to the ordinary invalid address response after that probe. The
machine captures a completed video reply, including its data, fault
and refusal, on a rising CPU edge. It returns that reply on the following
edge while suppressing a duplicate video command. A new transfer has
zero age and cannot consume a canceled prefetch's reply. This adds one
wait at each end of graphics MMIO. IRQ sources still feed the pending
register. The machine holds the request through a video stall.

The arbiter captures one command, full 32-bit byte address and 32-bit
payload at grant and presents them until completion. The two DMA lists
share the CPU address space, including MMIO. The device sees the same
70 request bits for either master. Remove the unused owner bit throughout
graphics. The compact system I/O port drops the old private disk and
console service signals, leaving 199 inputs and 92 outputs. The shared
disk implementation's private start and address stay tied low here.

Each sequencer now takes 76 input bits and returns 102 bits. The 32-bit
`reg_data` input comes only from CPU register writes. The existing
`data_in` carries completed list reads. They are sampled on rising CPU
edges under separate enables. No device reply can program list or
descriptor bases through the CPU configuration port. For compact system
I/O the read address clock is the falling CPU edge. The disk and text
RAMs have half a CPU cycle for address and half for data, with writes
still on rising edges. This does not add a guest wait.

Remove the machine's deferred PCM reply. The sound port presents its
own completion. The sample adapter holds the word address, direction and
write data stable from request to acknowledgement, and synchronizes reset
in the memory domain. A previously accepted memory transfer can drain.
The sample bus carries VALID, WRITE, a 16-bit word index and 32-bit
data into the memory controller. The controller returns ACCEPT, REPLY
and 32-bit data. The same single-word transfer applies at index FFFF.
No slot phase, speculative word or urgency signal crosses this bus.
The PCM timebase stays inside audio. This supersedes the auxiliary
port counts in ADRs 0051 and 0052. The compact memory controller has
128 input, 90 output and 16 bidirectional bits. Audio has 83 input and
120 output bits. CPU byte addresses remain 32 bits.

## Verification

The [elaboration check](../../fpga/test/compact/isolation.py) follows
the drivers of the machine's device inputs through combinational logic
and checks the register boundaries separately. The
[post-fit check](../../fpga/mister/report-isolation.tcl) looks for
timed paths between register groups. Both checks are needed. Logic
optimization can eliminate a spare signal, and timing can pass despite
an unintended connection. A legal bus path can still miss timing.
