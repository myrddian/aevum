<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
# MiSTer programmable synthesis revision 2

**Integrated in compact V2** under
[ADR 0061](../../archive/adr/0061-audio-dsp-v2.md). [Build and test](../../fpga/sound/synth/README.md).

This revision extends the [device](synth-dsp-v1.md), [ISA](../isa/synth-dsp-v1.md)
and [image ABI](../abi/synth-dsp-v1.md) for audio only. They apply except as amended here.
Keep the 12 PCM voices and the current mixer. Only the synth is replaceable. Build 51 lacks
both revisions. Budget 2,500 required ALMs for the standalone replacement including factory
support, decode, memories and DSP arithmetic. Measure separately from the GUS and board.

The compact emulator implements the device for [kernel v13](../abi/kernel-v13.md).
[Assemble and play a patch](../../toolchain/dsp/README.md) with the supplied shell disk.
The [board endpoint](../../fpga/sound/compact/cons32_audio_endpoint.sv) implements the same register window.

## Boundary and ownership

One synchronous unit owns the program, factory state, arithmetic and outgoing frame register.
Its caller is the compact audio endpoint after full F005Bxxx selection. Internal RAMs,
multipliers, scheduler and pipeline stages share that owner. They expose no ports to peers.
Clock the unit at 64 MHz. The parent qualifies each accepted audio transaction once on
the 64 MHz edge E aligned with its 32 MHz bus edge. Drive offset and data by E−1.
Capture both and the structural SHAPE check on E−1. Present accept and writing on E.
There are two DSP clocks per CPU cycle. Separate accepted transfers by at least
four clocks. The caller can cancel after setup by keeping accept low. No clocks are gated. A held bus that has
not completed presents no accept. The parent checks width, alignment and holes as before.

| Direction | Pins | Source or consumer |
| --- | --- | --- |
| in | clk, reset, tick, accept, writing (1 each) | PLL, synchronous active-high machine reset, one pulse per GUS tick, completion and direction from the local bus |
| in | offset[11:0], data[31:0] | aligned local byte address and write payload on E−1 |
| in | shape_word[31:0] | a separately registered copy of data, used only to check the SHAPE word |
| out | q[31:0], refusal[2:0] | pre-edge read and write refusal to the bus mux. Sample on accept |
| out | left, right, send (22 signed each) | mixer captures the completed contribution on tick |

81 input and 101 output bits. One standalone clock pin, 181 virtual signal bits,
zero additional board pins. Reset wins over all operations. PCM registers stay in
GUS. The parent ORs q into RAMP_STATUS on a read and keeps the original low bits.
For signature detection the adapter also reports intervening completed PCM words. No endpoint
sees the CPU owner or requests memory. The parent can latch a tick result for delayed mix.
Sample the sums immediately before tick. They are unspecified between ticks.
A missed deadline, stopped engine or canceled result gives zero. Reset suppresses publication.

Example transaction sequence. A PARAM accepted on edge E enters a local edit RAM.
An APPLY on E+4 seals it. On tick N strictly after E+4 the DSP copies it into live RAM
before control issue. Writes during the copy go to the other page. The result enters the
mixer on N+1. With accept low no cursor advances. A QUIET before N drops the edit, mutes
the next contribution and never stalls PCM. The synchronous RAMs take one clock to read.
Four interleaved contexts separate dependencies. One shared 24-bit multiplier handles
user products and interpolation. The factory scan uses a separate signed sample
by unsigned gain product under [ADR 0065](../../archive/adr/0065-factory-scaling.md).
It retains bits 23 through 8 after each gain and visits eight voices in 56 clocks.

## Image and schedule

ID is 44535002 hex. Kernels accept either recognized major and check image support.
Retain revision 1 images and their 1,024-word payloads, Q1.15 arithmetic and scheduling.
For revision 2 set both file versions to 2 and SHAPE bit 31. Keep voice fields and
reserve bits 15–13 as zero. Bits 23–16 and 30–24 count groups of four control and
effect issues respectively. A nonempty section costs eight extra clocks after control
or before effects. Refuse unless L+C+F ≤ 512 and V×L+C+F+8×(nonempty sections) ≤ 1280.
Here C and F are instruction counts. COST counts actual issues excluding handoff.
COUNTS bits 13–0 contain the cursor. All other fields retain their locations.

The same 32-byte header precedes 8,960 little-endian words. Store 512 instructions
(voice body, control, FX, zero padding), 256 parameter words and 8,192 sign-extended
16-bit table entries. Total 35,872 bytes including header. Use the same CRC rule.
Both image types start at cursor zero. With a full image, a further IMAGE write
is Value. Each control page holds 32 edits. The boot probe remains unchanged. Table bank zero supplies legacy TABLE.
RUN clears state, restores defaults and primes silently. An image using FX primes for
24 ticks to scrub the 32,768 signed 16-bit delay words. Other programs prime for one.
Allow at least 27 intervals before timing out a RUN. Cleanup and STOP preserve the image.

Order is control, voices, FX. Control and FX each execute one flat stream. Issue i
in each stream selects local context i modulo 4, so a dependent instruction uses
the same lane four slots later. Each lane starts with fresh registers, T and A.
PARAM uses an absolute 8-bit index in these sections. LOAD and STORE access 16
persistent words per lane in separate control and FX banks. VOICE returns the lane.
In voices retain revision 1 record addressing. Compile modulation routes, note allocation,
arpeggios and tuning in software. Run ramps and audio-rate modulation locally.
The control stream publishes words for voices or FX. With FX present, capture dry sums
after voice drain and clear dry buses for the stereo return. Retain the mono send.
FX never reads PCM. No jump, unbounded loop, external address or audio input port.

## Additional instructions

Use the existing hex opcode and field positions. Reserved fields must be zero.
Wide products are signed 24 × 24. Wide MAC saturates to 56 bits. Extract with
nearest rounding, ties away from zero, and saturation to signed 24 bits.
Keep one A per context. Do not mix widths without starting a new accumulation.
Keep narrow MAC saturation at 40 bits. No new instruction is legal in revision 1.

| Hex | Fields | Operation |
| --- | --- | --- |
| 19 | WSET x,y | A = I(x) × I(y) |
| 1A | WMAC x,y | Add wide product to A |
| 1B | WGET d,k | Extract A shifted right 22+k bits, k = 0 or 1 |
| 1C, 1D | FSET k, FMAC k | WSET or WMAC on simultaneous LOAD k[5:0] and PARAM k[13:6] |
| 1E | WAVE d,x,k | Interpolate bank k (0–15) at U(x). Top 9 bits index, next 14 bits fraction. Round the signed difference product divided by 16384 as above and add the first sample. Wrap within bank |
| 1F | CONTROL d,k | Read control word 0–63 after control finishes, unavailable in control section |
| 20, 21 | DREAD d,k, DWRITE x,k | FX only. Read signed 16 bits or store low 16 at (2×frame + k) modulo 32768, 0 ≤ k < 32768. Frame zero starts at zero |
| 22 | INPUT d,k | FX only. Dry sum 0 left or 1 right clamped to 21 signed bits |

Control cannot issue LEFT, RIGHT or SEND. If either global section is present,
all 256 absolute PARAM indices are available for host edits. Address control word 16×lane+index. Read delay addresses before overwriting them.
A read sees writes from earlier issues. Never write the same delay address twice
within a frame. The processor checks issued fields, indices and section permissions.
Invalid encodings fault the frame. PC in FAULT remains the low byte. Bit 21 adds
PC bit 8 for control and effects. Clear bad state before reuse.

## Programming example

Use V = 8, L = 120, C = 120 and F = 184. SHAPE is AE1E0777 hex. The deadline includes 960 voice slots, 120 control
slots, 184 return slots and both eight-clock transitions. COST reports 1,264.
The first 120 instructions are the voice body. Words 120–239 supply the control
stream and 240–423 the return stream. Pad the remaining 88 instructions with zero.
The controller may run fewer operations by dropping unused routes at compile time.
For example, compute an LFO in control lane 0 and STORE index 1. Each voice reads
CONTROL index 1, then applies its modulation depth to the shared value.

Stereo delay can use lane 0 for left and lane 1 for right. DREAD each tap before
replacing it. At 44.1 kHz a 250 ms delay uses 11,025 frames. Use offsets 10718
and 10719 to fetch them and 0 and 1 to store the new pair. Use INPUT for the current
dry samples. Clip before DWRITE or LEFT and RIGHT if sending a full 21-bit sum.
Read and mix feedback at a fixed gain with the wide MAC. A single 64 KiB ring
can store at most 16,384 stereo frames. There is no CPU, video or sample-RAM path.

## Acceptance

Check both formats, arithmetic extremes, operand pairing, table wrap, simultaneous
reads and writes, parameter order, section isolation, stereo history, release and
restart, and factory compatibility. Exercise 1,448-clock periods. Fit the whole
standalone block on 5CSEBA6U23I7 at 64 MHz, reporting resource and timing results
separately from functional tests and any board-level claims.

## Compact board adapter

The 32 MHz and 64 MHz outputs of the same PLL have coincident rising edges.
A local toggle selects one of two DSP edges for tick and MMIO completion.
The clock continues during bus and graphics stalls. No combinational path
connects video state to audio reset or to the sample clock.

A factory, DSP or RAMP_STATUS transfer normally occupies three CPU cycles.
The first rising edge captures the request. The DSP registers its address,
data and SHAPE check. The next CPU rising edge captures readback and refusal.
If that edge coincides with a sample tick, the adapter repeats the capture
one clock later to see the updated state. The final common rising edge accepts
the word once and returns READY. A tick on that final edge sees pre-write
state. The bus holds its request and payload through completion.
The shared ramp port retains its twelve W1C flags and returns the signature
only in the high bits.

Other PCM words use the original GUS timing. Only completed PCM words break
a pending discovery sequence. The adapter reports that event in the following
slot, ahead of any subsequent staged access. A waiting RAM operation does
not issue a synth transaction. The DSP cannot move the sample cursor.
