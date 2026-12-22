<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Packed VRAM blits on compact MiSTer

This change starts from [build 62](compact-multiply.md) with the wide CPU
multiply and the 61b audio DSP. It changes the blitter and its compact
emulator timing model. The game, library API, CP packet and transfer bus
are unchanged.

**Status** — Builds 63c through 63g missed timing. [Build 64](../../archive/mister-builds/compact-64.md)
closed timing with the packed blitter, wide multiply and a registered
SDRAM mask. It booted RAILBALL on a physical MiSTer.

## Data path

The CP clips the operands, checks their extents and selects traversal order.
The [blitter](../graphic/compact/vr_blitter.sv) receives six issue words.
Its [packed path](../graphic/compact/blitter_copy.svh) handles VRAM rectangles
with arbitrary source and destination byte offsets, pitches and widths.

| Operation | Source | Old destination | Writes |
| --- | --- | --- | --- |
| Replacement COPY | One sector on a miss | None | Masked 64-bit words |
| Colour-key replacement | Same | None | Opaque lanes only |
| Replacement FILL | None | None | Existing packed row writer |
| XOR, AND or OR on COPY, KEY or FILL | As above | One sector on a miss | Enabled lanes only |

The two private 128-byte buffers hold one source and one logic operand
sector. Each has a separate tag and valid bit. Adjacent rows may reuse the
same sector within the command. INIT invalidates both before the next
operation. Writes never trigger verification reads.

A row processes up to eight destination pixels at a time. A register holds
the trailing bytes from the previous source word across a sector boundary.
The aligner combines them with the next word, then applies clipping and
the colour key. A transparent word skips the destination access because a zero
byte enable on this bus requests a read. A partial last beat can use only
the saved bytes. The CP's reverse bit traverses rows and words backwards
and mirrors the lane order so overlapping copies preserve the source.
The old byte path still handles line, expand and local-memory operations.
The TRAM band exporter remains separate.

## Idle-bus replay

The [blitter test](../test/compact/copy_test.sv) replays the
[RAILBALL rink copy](../../examples/railball/raster.c) independently of the
game. It copies a 640 × 384 viewport from a 960-byte pitch to a 640-byte
pitch with destination Y of 56. The source starts at twice the camera X.
The responder accepts requests immediately, returns sixteen 64-bit beats
per read and acknowledges each write on the next edge.

| RTL | Camera X | Sector reads | Write requests | Graphics clocks | At 64 MHz |
| --- | --- | ---: | ---: | ---: | ---: |
| 61b / 62 | 80–83 | 245,760 | 245,760 | 5,406,727 | 84.48 ms |
| Packed | 80 | 2,304 | 30,720 | 167,815 | 2.62 ms |
| Packed | 81–83 | 2,304 | 30,720 | 168,583 | 2.63 ms |

Through the DDR bridge in the [bus copy test](../test/compact/copy_bus_test.sv),
the packed copies take 170,119 and 170,887 clocks. The bridge registers each
command before it reaches the HPS port, adding one clock to each of the 2,304 reads.

The reads transfer 31,457,280 bytes before and 294,912 bytes after.
The useful source payload is 245,760 bytes. Efficiency rises from 0.78%
to 83.33% at these four offsets. The extra 768 clocks for unaligned
sources prime one word per row. This measures an individual command.
DDR wait states, display contention, sprite commands and software overhead
are outside the replay.

The compact emulator counts sector changes in traversal order, including
cross-row hits. Each miss costs 19 clocks. Each row takes three clocks plus two
when priming the aligner. Plain COPY costs four clocks per beat.
Colour-key replacement and logical fills cost five per written beat.
Logical COPY and KEY cost six. Transparent beats skip the bus and take
three clocks.
Charges exclude the six issue words and INIT, and round up once per
rectangle to 16 MHz CPU ticks. Replacement fills retain their original cost.

The [bus replay](../test/compact/copy_bus_test.sv) uses the real fabric,
DDR bridge and protection handshake with a simulated RAM responder.
At X=80 and 81 it gives the same idle results. A stress case at X=83
inserts 16 clocks of read latency, periodic backpressure, gaps in the read
stream and 5,043 competing video sector reads. It completes in 398,429
clocks (6.23 ms). Every accepted write carries the expected payload,
byte enables and address, and receives one cache invalidation.
The traffic generator is synthetic. These results do not predict a game's
frame rate on a physical MiSTer.

## Timing work

The first combined fit (63a) missed setup by 1.312 ns. Across the corners,
479 of 551 failed checks started at two bits of the last-lane counter.
The remaining checks started in the upload controller (71) and PP (1).
In 63b the blitter registers byte enables, data and the decision to write
before making a bus offer. Replacement COPY retains its original packed
cadence. Colour-key and logic operations have dedicated preparation
steps. The two small buffers request MLAB storage.

63b closed setup. Its 23 negative hold checks were all from HPS DDR
return registers to the MLAB write port of the logic operand buffer.
63c registers the return data, index, destination and valid bit on the
same clock. A final cycle commits the sixteenth beat before a stored
word is used. This costs 2,304 clocks (36 microseconds) in the viewport
example. No timing exceptions, clock changes or game edits were used.

## Full board measurements

The standard fits through 63c use the same clocks, device, options and
seed 8 as 61b. The next four placements reuse the 63c synthesis database.
Required ALMs use Quartus's estimate after packing. Placed ALMs count the
sites occupied in that layout. The blitter and CPU are included in the
board figures. Other logic also changes packing between fits.

| Resource | 61b | 62 | 63a | 63b | 63c |
| --- | ---: | ---: | ---: | ---: | ---: |
| Board required ALMs | 31,392 | 31,411 | 31,570 | 32,300 | 32,045 |
| Board placed ALMs | 34,822 | 34,762 | 34,903 | 35,407 | 35,270 |
| Board registers | 29,378 | 29,373 | 29,614 | 29,577 | 29,664 |
| Board M10Ks | 458 | 458 | 462 | 458 | 458 |
| Board hardware DSPs | 62 | 62 | 62 | 62 | 62 |
| ALU required ALMs | 349.4 | 404.9 | 378.9 | 415.2 | 405.9 |
| Blitter required ALMs | 567.3 | 555.6 | 920.4 | 1,136.5 | 1,126.3 |
| Blitter registers | 647 | 653 | 875 | 858 | 934 |
| Blitter M10Ks | 0 | 0 | 4 | 0 | 0 |
| Blitter hardware DSPs | 2 | 2 | 2 | 2 | 2 |

The 63c layout leaves 6,640 sites empty. Quartus estimates 9,865 ALMs
free after packing. There are 95 unused M10Ks and 50 unused DSP blocks.
The router estimated 33% average and 57% peak interconnect usage.

The only failing 63c endpoint was the 128 MHz memory controller's
internal path from `state[1]` to `SDRAM_A[11]`. Both slow corners
missed setup. The external SDRAM data and command pins passed.
The CPU multiplier had at least +1.672 ns setup slack, the blitter's
internal paths had +1.311 ns and its outgoing paths had +0.195 ns.

| Layout | Seed | Required ALMs | Placed ALMs | Registers | DSPs | Setup (ns) | Hold (ns) | Failed checks |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 63a | 8 | 31,570 | 34,903 | 29,614 | 62 | −1.312 | +0.085 | 551 |
| 63b | 8 | 32,300 | 35,407 | 29,577 | 62 | +0.044 | −0.117 | 23 |
| 63c | 8 | 32,045 | 35,270 | 29,664 | 62 | −0.117 | +0.103 | 2 |
| 63d | 7 | 31,981 | 35,325 | 29,707 | 63 | −0.628 | −0.252 | 18 |
| 63e | 9 | 31,972 | 35,244 | 29,618 | 63 | −0.413 | +0.115 | 182 |
| 63f | 10 | 32,023 | 35,297 | 29,680 | 63 | −2.797 | +0.066 | 26 |
| 63g | 11 | 31,974 | 35,259 | 29,773 | 62 | −0.177 | +0.099 | 4 |

Checks count individual paths across corners. One endpoint can fail in
more than one corner. In 63d the blitter-to-DDR and upload paths missed
setup, and an audio payload bit missed hold. In 63e setup failed inside
the upload controller, PP and memory controller. The extra DSP in 63d
through 63f comes from the framework's `yc_out` block.

In 63f the external SDRAM inputs and PP failed setup. In 63g both
`SDRAM_A[11]` and a blitter-to-DDR output missed setup. Build 63c
used seed 8. In 63c the SDRAM setup path misses by 0.117 ns
at 100 °C and 0.076 ns at −40 °C. It has four logic levels. Both checks
start at the same state register and end at the same address register.
The worst hold, recovery, removal and minimum pulse width slacks are
+0.103, +4.071, +0.331 and +0.781 ns respectively.

The 63c fit passed the 145-pin assignment audit, isolation and 408 SDRAM
pin checks. As in build 62, four inputs and 50 outputs remain unconstrained.
All clocks have constraints. No 63-series bitstream passed timing.

## Verification

Use the [build 62 procedure](compact-multiply.md#reproduction).
Run `make test`, `sh fpga/test/compact/bus.sh` and
`sh fpga/test/compact/test.sh` with the compact guest files.
The bus suite includes 1,792 blitter cases, the DDR replay, the FILL
and ENDB tests and CPU, graphics and DSP integration. It checks reverse
overlap, all byte alignments, 4,096-byte rows, fault handling, reset,
backpressure, transparency and all logic modes. The emulator tests
check sector and clock counts for aligned and unaligned copies,
transparent masks and destination reads.

The earlier scalar timing can be reproduced with the same `copy_test.sv`
testbench and build 62 graphics RTL by passing `+scalar` to the test
executable. The RAILBALL executable is byte-identical to the 61b build.
Use the new microcode with the new CPU. Hardware playback and frame
rate still require a physical board test.
