<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Synthesis DSP instruction set v1

**Status — implemented, and extended by [revision 2](../devices/synth-dsp-v2.md).** Companion to the [compact synthesizer](../devices/synth-dsp-v1.md) and
[image ABI](../abi/synth-dsp-v1.md). This local ISA does not change the native CPU or its microcode.
All integer bit indices are zero-based, least significant first. Opcode numbers are hexadecimal.

## Scheduling

SHAPE bits 7–0 encode body length minus one, bits 12–8 voice count minus one.
The other bits must be zero. Legal voice counts V are multiples of four from 4 to 32.
Length L is 1–256 and `V × L <= 1280`. A patch chooses one shape. Change shape with a new load.
A synthesizer voice may implement multiple operators in one body. A silent voice still consumes its slots.

| V | Words per voice in each local bank | Maximum instructions per voice | Example |
| ---: | ---: | ---: | --- |
| 4 | 64 | 256 | Multi-stage instrument |
| 8 | 32 | 160 | Four operators |
| 12 | 16 | 106 | Modulation and filter |
| 16 | 16 | 80 | Two operators |
| 20 | 8 | 64 | Wavetable with modulation |
| 24 | 8 | 53 | Pulse and noise |
| 28 | 8 | 45 | Simple oscillator |
| 32 | 8 | 40 | Wavetable |

Each frame visits groups of four voices in increasing order. In a group, issue PC 0 for all four voices
in order, then PC 1 and so on through L−1. The next group follows with no bubble. For issue number i,
starting at zero, group = floor(i / (4L)), PC = floor(i / 4) modulo L, and voice = 4 × group + (i modulo 4).
Issue i occurs at DSP clock 80+i of [the frame](../devices/synth-dsp-v1.md#sample-deadline).
There is one issue slot per clock. The four contexts hide dependencies, with no instruction pairing.
No jumps, waits, traps into guest code, dynamic addresses outside local storage or early exits.

A voice sees the result of its preceding instruction, including memory stores, four clocks later.
Implementations must forward when necessary. Consecutive groups can reuse physical contexts but must
start with clean transients. Timing includes NOPs, explicit loads and stores. There are no architected
load delays, hidden branch penalties or hardware hazard stalls. COST counts V × L on a successful user frame.

## Storage and numeric rules

| Resource | Capacity and reset |
| --- | --- |
| Program | 256 × 32, read only during execution |
| Initial and live parameters | Two banks of 256 × 24. Copy the immutable initial bank at RUN |
| State | 256 × 24, clear at RUN and persist across frames |
| Wave table | 512 × signed 16. Loaded with program and shared read only |
| Per-voice transients | R0–R7, 24 bits each, predicate T, signed 40-bit accumulator A. All start at zero every frame |
| Frame sums | Dry left, dry right, wet. Each starts at zero once per frame |

The factory program and its state are separate from user storage. The record stride S is the largest power
of two no greater than floor(256/V). Voice v maps local index k to v × S + k. Local indices must be less
than S. Programs cannot access a neighbour's record. R0 always reads zero. Any instruction with a register
destination must use R1–R7. The compiler must use NOP to discard an operation.
T starts false for each voice on each frame. Only LT writes T. SEL reads T without clearing it.

Define U(x) as the low 24 bits, I(x) as those bits interpreted in two's complement, and Q(x) as the signed
low 16 bits, representing a Q1.15 value. Q operations ignore source bits 23–16. Sign-extend signed results
when writing 24 bits. Arithmetic is exact until a specified truncation. Define sat(n,x) as clipping to
[−2^(n−1), 2^(n−1)−1]. Define round15(x) as sign(x) × floor((abs(x)+16384)/32768), with zero mapping to zero.
This rounds ties away from zero. Use enough intermediate bits for the most negative accumulator.
Phase wraps modulo 2^24 units, with 2^24 units per turn. An increment of 65,536 gives 44,100/256 Hz.

## Encoding

Each instruction uses bits 31–26 for opcode, 25–23 for destination d, 22–20 for x, 19–17 for y
and 16–0 for unsigned immediate k. In the table x and y mean register contents. Unlisted fields must be zero.
A field listed as a source may name R0. LIT is the sole alternate encoding. A reserved bit, out-of-range
immediate or unknown opcode is illegal. Illegal local memory indices and R0 destinations are operand faults.

| Op | Mnemonic and fields | Operation |
| --- | --- | --- |
| 00 | NOP | No change |
| 01 | LIT d,k | Bits 22–0 hold a signed 23-bit literal, sign-extended to 24 bits |
| 02 | PARAM d,k | Read live parameter k in this voice |
| 03 | LOAD d,k | Read state word k in this voice |
| 04 | STORE x,k | Store U(x) to state word k in this voice |
| 05 | ADD d,x,y | U(x+y), also the wrapping phase accumulator |
| 06 | SUB d,x,y | U(x−y) |
| 07 | AND d,x,y | U(x AND y) |
| 08 | XOR d,x,y | U(x XOR y) |
| 09 | SHL d,x,k | U(x × 2^k), k ≤ 23 |
| 0A | ASR d,x,k | floor(I(x)/2^k), k ≤ 23 |
| 0B | LT x,y | Set T to I(x) < I(y) |
| 0C | SEL d,x,y | T ? U(x) : U(y) |
| 0D | CLIP d,x | sat(16,I(x)) |
| 0E | MUL d,x,y | sat(16,round15(Q(x) × Q(y))) |
| 0F | SETACC x,y | A = Q(x) × Q(y) |
| 10 | MAC x,y | A = sat(40,A + Q(x) × Q(y)) |
| 11 | GETACC d | sat(16,round15(A)), leaving A unchanged |
| 12 | TABLE d,x | Signed wave table entry floor(U(x)/32768) |
| 13 | RAMP d,x,y,k | Move I(x) toward I(y) by min(k,abs(I(y)−I(x))) without overshoot |
| 14 | LEFT x | Add Q(x) to dry left |
| 15 | RIGHT x | Add Q(x) to dry right |
| 16 | SEND x | Add Q(x) to wet |
| 17 | VOICE d | Zero-based voice number |
| 18 | OR d,x,y | U(x OR y) |

Each mix instruction adds to a signed 27-bit sum, enough for 1,280 contributions of either polarity.
At frame end clamp each sum to signed 21 bits and sign-extend it onto the signed 22-bit mixer input.
For example 32 × −32,768 is legal. Saturation occurs after summation so cancellation remains exact.
No user operation changes the master gain or PCM filter. SEND uses the same mono filter as PCM.

## Review vectors and patches

The examples use the mnemonic syntax above. A semantically silent instruction word is all zero.
Examples of exact words are `PARAM R2,0 = 09000000` and `LEFT R6 = 50600000`.
Reassemble examples from fields when testing. The assembler must reject truncating an operand.

### Thirty-two wavetable voices

Each record has increment P0, target level P1, left gain P2 and right gain P3.
Use positive Q1.15 gains, phase state S0 and level state S1.
Assume a signed periodic table. The ramp step is 256 units per sample.
For a note release write zero to P1.

```text
LOAD  R1,0
PARAM R2,0
ADD   R1,R1,R2
STORE R1,0
TABLE R3,R1
LOAD  R4,1
PARAM R5,1
RAMP  R4,R4,R5,256
STORE R4,1
MUL   R3,R3,R4
PARAM R5,2
MUL   R6,R3,R5
LEFT  R6
PARAM R5,3
MUL   R6,R3,R5
RIGHT R6
```

L = 16, V = 32, SHAPE = `00001F0F`. There are 512 issues per sample, leaving 768 available.
With all other voices silent, P0 = 65,536, P1 = 32,767, P2 = 16,384, P3 = 0 and table[2] = 16,384,
frame zero advances S0 to 65,536 and S1 to 256. The dry left bus gets 64, the other buses get zero.
The vector describes the synth contribution before master gain.

### Two-operator phase modulation

Use the same table as a sine waveform. Take P0–P2 as modulator increment, modulation index and
carrier increment. P3 is carrier amplitude, P4 and P5 are left and right gains.
Use S0 and S1 for phase. Feed the modulator into the carrier lookup phase only.

```text
LOAD  R1,0
PARAM R2,0
ADD   R1,R1,R2
STORE R1,0
TABLE R3,R1
PARAM R4,1
MUL   R3,R3,R4
SHL   R3,R3,8
LOAD  R1,1
PARAM R2,2
ADD   R1,R1,R2
STORE R1,1
ADD   R2,R1,R3
TABLE R3,R2
PARAM R4,3
MUL   R3,R3,R4
PARAM R4,4
MUL   R5,R3,R4
LEFT  R5
PARAM R4,5
MUL   R5,R3,R4
RIGHT R5
```

L = 22, V = 16, SHAPE = `00000F15`, 352 issues. This leaves 58 instructions per voice for envelopes,
feedback or additional processing. Repeated phase modulation can implement FM-style patches.
For an independent frame-zero check use P0–P5 = [65536, 16384, 65536, 16384, 16384, 0],
table[2] = 16384 and table[66] = 4096. The modulation term is 8192 shifted left by 8. The carrier
lookup index is 66, S0 and S1 end at 65536, and the left and right contributions are 1024 and 0.
The cycle counts are ISA allocations. Actual clock closure and chip compatibility need independent tests.

### SID-style instrument

This example implements a three-oscillator instrument using only the public ISA.
It supports saw, variable pulse, triangle, noise, hard sync, triangle ring modulation
and a linear ADSR envelope. The gate is sampled once per frame. It uses the same
host-controlled filter as filtered PCM. It models neither a physical SID clock nor
the factory register interface.

| Active oscillators | V | L | SHAPE | Issues | Remaining slots |
| ---: | ---: | ---: | --- | ---: | ---: |
| 3 | 4 | 152 | `00000397` | 608 | 672 |
| 6 | 8 | 152 | `00000797` | 1,216 | 64 |

Each group of four runs one trio with its fourth context muted. Each active context
maintains three phases in the order self, predecessor, predecessor's predecessor.
For a ring A ← C ← B ← A, store A/C/B, B/A/C and C/B/A respectively. Compute all
three rises before sync and use the synchronized predecessor sign for ring modulation.
This avoids cross-voice data paths. Change all copies of an increment or mask in one
APPLY. Replacing all nine phase controls for all three records takes 27 of 32 writes.

| Local words | Meaning |
| --- | --- |
| P0–2, P3–5, P6–8 | Three increments, three sync masks, three run masks. Clearing run asserts TEST |
| P9, P10 | Ring mask and unsigned 12-bit pulse threshold |
| P11–14 | Select saw, pulse, triangle or noise with exactly one enabled mask |
| P15 | Gate, zero or one |
| P16–19 | Sustain level and attack, decay and release steps. Each ranges from 0 through 32767 × 128 |
| P20–22 | Signed Q1.15 dry left, dry right and filter gains. Zero all three to mute |
| S0–8 | Synchronized phases, advanced phases and rising edge masks |
| S9–13 | Complemented noise register, signed waveform, envelope level, previous gate and attack flag |

Use `FFFFFF` for an enabled mask and zero otherwise. The program uses 23 parameters,
14 state words and no table. It spends 30 instructions on phase advances and edges,
27 on noise, 21 on sync, 32 on waveform selection, 31 on the envelope and 11 on mixing.

The following [image](../abi/synth-dsp-v1.md#image-format) test uses SHAPE `00000397`,
PATCH_ID `53494401` and one audible saw. Start with zero parameters. In voice 0 set
P0 = 4194304, P6–8 and P11 = `FFFFFF`, P15 = 1, P17 = 2097152, P18 = P19 = 1
and P20 = P21 = 16384. Leave the other contexts muted. Pad the program and table
with zeros. The CRC is `0A5D2378`. On frame zero S0 reaches 4194304, S10 is −16384,
S11 is 2097152 and the three output sums are −4096, −4096 and 0.

Program words in PC order, hexadecimal, before little-endian serialization.

```text
0C800000 09000000 15940000 0A000006 1DB80000 10300003 21160000 1D260000
29200017 10200006 0C800001 09000001 15940000 0A000007 1DB80000 10300004
21160000 1D260000 29200017 10200007 0C800002 09000002 15940000 0A000008
1DB80000 10300005 21160000 1D260000 29200017 10200008 0C800000 0D000003
21940000 1DB40000 25B00004 29B00017 04FFFFFF 05000001 25200017 20940000
0E000009 22420000 2AC00016 2B400011 22DC0000 07000001 1EDC0000 27400001
1F620000 636A0000 23680000 1F660000 224C0000 22420000 09000006 1E440000
10400009 0C800003 09000003 0D800007 1D260000 21940000 1CB20000 10100000
0C800004 09000004 0D800008 1D260000 21940000 1CB20000 10100001 0C800005
09000005 0D800006 1D260000 21940000 1CB20000 10100002 07800FFF 0C800000
2910000C 1D2E0000 0980000B 1DA60000 0A00000A 2C280000 0A00000C 32080000
61B80000 0E000001 0A800009 1E4A0000 22420000 2A400017 2A90000B 224A0000
0A80000D 1E4A0000 61B80000 0E000009 2A40000B 224E0000 0A80000E 1E4A0000
61B80000 1DBE0000 06000800 19B80000 25B00004 1030000A 0C80000B 0D00000C
0D80000D 0A00000F 1040000C 2C280000 31C60000 1DB80000 0A800011 16D20000
07007FFF 27600007 2C5C0000 32DC0000 31300000 1020000D 0B000012 1B1C0000
0B800010 2C6E0000 337C0000 2C060000 335C0000 0B800013 1B9E0000 2C700000
338E0000 2C080000 30EE0000 1010000B 28900007 0D00000A 39220000 09800014
39A60000 50300000 09800015 39A60000 54300000 09800016 39A60000 58300000
```

### Local memory and issue limits

A 32-voice wavetable record uses four of eight parameters and two of eight persistent state words.
The two-operator patch uses six of sixteen parameters and two of sixteen state words. For an eight-voice
four-operator patch, reserve six parameter and four state words per operator. Eight parameter and
sixteen state words per voice then remain for pitch controls, routing and feedback. A proposed budget
of 32 instructions per operator and 32 for mixing totals 160 per voice. This allocation still needs an
assembled four-operator program. Hardware cannot silently drop an operator to satisfy the deadline.

### Arithmetic checks

- `ADD(FFFFFF,1)` wraps to zero. ASR of `FFFFFF` by 23 returns `FFFFFF`.
- MUL of `8000` and `8000` returns `007FFF`. MUL of −1 and 16,384 returns `FFFFFF`.
- SETACC of −32,768 and −32,768 followed by MAC of −32,768 and 32,767 leaves A = 32,768. GETACC returns one.
- RAMP from 9 to −2 with k = 16 ends at −2. TABLE at phases `000000` and `FFFFFF` selects slots 0 and 511.
- A 32 × 40 schedule is legal. A 32 × 41 schedule is refused. A 4 × 256 schedule is limited by code capacity.
