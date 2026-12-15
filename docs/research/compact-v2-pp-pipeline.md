<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact PP pipeline contract

The [existing port widths](../../fpga/mister/compact-ports.md) and 64 MHz
rising edge stay unchanged. The four lanes share one address generator,
one register file per lane, one ALU per lane and one outstanding memory
transaction. Only independent address calculations may run ahead of the
oldest instruction. No new device connections or external pins are needed.

* The CP scoreboard counts up to three group commands in a draw, including
  the existing adapter register. A ready/valid handshake on the 45-bit
  issue bus transfers one group. The PP owns its coordinates and band
  word from then on. It accepts at most two. Configuration, row updates
  and the next draw wait for all previous group replies.
* The PP wrapper returns one in-order completion on the existing 35-bit
  shade bus after the output word has completed, or after an empty mask.
  A terminal fault cancels all younger groups and parks the interface
  until reset. The CP discards outstanding group credits on this fault.
  Reset invalidates all pipeline stages without writing pending results.
* On the private engine interface (175 inputs, 145 outputs), idle grants
  one start credit. In streaming mode the address stage may accept a
  second group before the older result returns. The wrapper forbids
  configuration during that interval. A new group may calculate a texture
  address while the previous group's fetch is outstanding. It cannot send
  a second request or modify lane state until the owner releases it.
  Non-streaming clients retain the single-start handshake.
* A REG coordinate waits for prior writeback. A tile holds its map
  context through the second address. Same-word ALU operands see FETCH
  writeback. Destination reads remain ordered for every program containing
  DST. Without DST, byte enables preserve untouched output bytes.
  Only enabled lanes of a valid result reach output TRAM.

## Implementation

The [PP](../../fpga/graphic/compact/cons32_pp.sv) advances the instruction
address on transfer into execution. The address stage has its own PC,
coordinates and active mask. The execution stage latches the ALU slot,
destination register, byte format, end marker and coordinates. The sampler
can compute the next independent address while the current pair waits for
data or runs its ALU. The request registers hold their values until the
memory operation finishes. The next pair cannot retire ahead of the first.

For example, A sends an affine request. B enters the address stage and
calculates its coordinates while A waits for a cache refill. B holds at
the address output until A releases the execution stage. When A writes
the band, B may already be executing. The [wrapper](../../fpga/graphic/compact/vr_pp.sv)
holds the two destination word indices in order. ALU-only groups can overlap
a previous result write. There is still a single register context for
arithmetic and one texture request at a time.

The [scoreboard](../../fpga/graphic/compact/cp_score.sv) counts pending
groups. The CP can decode the next command while they finish, and gates
the start of a new draw at POS. This preserves the fault PC when ENDB
follows a draw. The earlier experiment waiting at the end of DRAW reported
word 3 instead of 6 for an injected fault. The original assertion now passes.

Two other changes contribute to throughput.

- A 16-bit bitmap records which configured FETCH slots use DST. A program
  without DST starts immediately. Short programs ignore stale slots beyond
  their final PC. The PP still reads the original band word on programs
  using DST and keeps those groups ordered.
- For wrapped non-power-of-two textures, the [sampler](../../fpga/graphic/compact/pp_sampler.svh)
  tries one subtraction per axis if every active magnitude is below twice
  that extent. It uses the existing subtractor and sign correction. Larger
  coordinates cost one extra clock to select the full 35-step remainder.

The CPU, guest software, shader binaries, clock ratios, frame publication,
cache size and band writer are unchanged. The full 640×480 software clear
remains in both AFTERGLOW captures.

## Captured list measurements

Verilator timed commit to retirement readiness at 64 MHz, with the same
input images as [47a](compact-v2-pp-issue.md). Replay omits guest setup,
scanout contention and the wait for publication. Each row is one frame.
The separate COPBLIT sweep below varies geometry across the full run.

| Capture | 47a ms | 48a clocks | 48a ms | Less time | Active Mpixel/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| AFTERGLOW opening | 96.35 | 3,261,724 | 50.96 | 47.1% | 12.03 |
| AFTERGLOW Velvet | 88.33 | 3,842,112 | 60.03 | 32.0% | 10.03 |
| COPBLIT solid | 18.27 | 858,168 | 13.41 | 26.6% | 11.75 |
| COPBLIT2 wire | 5.82 | 372,712 | 5.82 | 0% | No PP |

Active throughput includes overdraw and lanes subsequently masked by the
shader. Opening submitted 612,864 active lanes and wrote 539,415 local
pixels. Clear occupancy fell from 998,400 to 537,630 clocks. The title
still accounts for 1,613,969 clocks. The front stage worked on coordinates
during 511,572 memory response wait clocks and 31,999 ALU evaluation clocks.
These overlap counts cover SEED through ADDRESS, excluding the wrap test
and blocked request registers.

All four ordered DDR streams matched 47a with zero added latency and again
with 24 added read clocks and deterministic DDR busy periods. There were
101,910 writes per setting. The band writes matched an independent shadow
of the PP byte enables and data. The three PP captures all ran without a
destination read. The output band transfer and PP still did not overlap.

### Control replays

| Change in sequence | Opening ms | Velvet ms | Solid ms |
| --- | ---: | ---: | ---: |
| 47a | 96.35 | 88.33 | 18.27 |
| Revised launch and destination handling, overlap disabled, original divider | 86.77 | 78.92 | 15.80 |
| Allow overlap, original divider | 65.92 | 60.03 | 13.41 |
| Allow overlap and short wrap | 50.96 | 60.03 | 13.41 |

The controls changed only temporary RTL copies. The first disabled
overlapping group acceptance, held the front stage during execution and
skipped DIV_TRY. The second skipped DIV_TRY only. Both matched each
original list's external memory transactions.

### COPBLIT rotation

The 180-frame sweep used guest mesh projection, bounding boxes and row
tables. Frame 27 reproduced the original list and tables byte for byte.
Each frame started from the same captured memory state. All 180 matched
47a's group counts and numbers of scratch words, external reads and writes.
The 48a range was 699,640 to 862,040 clocks, averaging 805,488 clocks
(12.59 ms). All 180 completed inside 16.67 ms, up from 26 on 47a.
The slowest left 3.20 ms before accounting for real board overhead.

## Verification

- [Overlapping groups](../../fpga/test/compact/pp_pipeline_test.sv) exercises
  two destinations, backpressure, stale DST, partial masks, faults and reset.
- [Issue tests](../../fpga/test/compact/pp_issue_test.sv) check dependencies,
  wrap boundary cases and fallback. An additional comparison with signed
  mathematical remainder checked 68,249 active lanes in 32,000 groups.
- [Terminal faults](../../fpga/test/compact/engine_fault_test.sv) include
  a full pipeline with two younger groups and only one terminal reply.
- Generated programs of lengths 1 through 16 produced the same requests
  and results as 47a for 16,384 individual groups, 50,423 requests and
  531 injected faults. A separate streaming comparison used 4,096 programs
  with six groups each. Of 24,576 starts, 20,480 overlapped a prior group.
  All 76,189 requests and all result words and masks matched 47a.

## Full board fit

The 48a intermediate build passed integrated guest execution and cold SDRAM
initialization. Quartus 23.1std.1, seed 1, the same 64 MHz target and
physical register retiming off gave 33,627 ALMs in final placement,
30,529 ALMs needed, 28,400 registers, 374 M10Ks and 60 DSPs. The PP
including its wrapper used 4,685.9 placed ALMs, 2,533 registers, 19 M10Ks
and 15 DSPs. All 145 pins verified with zero virtual pins.

Minimum setup and hold were +0.027 ns and +0.073 ns over all corners.
No violations were reported. The 1,240 isolation checks and 408 SDRAM
checks passed. The [combined design](compact-v2-band-pipeline.md) adds span clears and overlap.

Local 48a RBF SHA-256 is
`0a2305bbccea58baf5dfb5be585391bf444b8f2481e328ad337e0be874edbc68`.
