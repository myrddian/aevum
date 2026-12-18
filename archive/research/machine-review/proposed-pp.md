<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# A PP that can retire one FETCH / ALU pair per clock

This is a design proposal. The [implemented PP64](pp-compute-results.md) uses
four lanes, eight interleaved groups and two tagged sample slots per group.
One pair per clock is a retirement limit. See the [replay results](pp-evolution.md)
for the sustained rates and the experimental changes since ADR 0064.

[Full-size proposal](proposed-pp.svg) · [Implemented PP](compact-pp.md) ·
[Current CP](compact-cp.md) · [Schedule model](proposed-pp-schedule.js) ·
[Instruction contract](../../../spec/graphics/pixel-processor-v1.md)

See [ADR 0064](../../adr/0064-four-lane-pp-compute.md) for the
[complete data path](pp-compute.svg) including numerical output and CPU readback.

![Proposed PP with separate texture and pair selection, four ALUs, local REMAP tables and in-order band writes](proposed-pp.svg)

**Design study against MiSTer build 51, revision `33b5caff`.** Keep one four-lane
SIMD array. Give the array a choice of ready groups on every clock. Fetch ahead
using a separate selector. A group waiting for a texture keeps its own state while
others advance. Both selectors work on the same draw.

One retirement updates the private state of four lanes at one PC. A nine-pair
program still needs nine retirements per four pixels. Even at the proposed peak
of 64 million vector pairs/s, that program's ceiling is 28.44 million pixels/s
before setup, stalls and partial masks. Only the final pair makes a group eligible
for band output. Only ordered group completion returns credit to the CP.

## What changes from build 51

| Resource | Implemented | Proposed experiment |
| --- | --- | --- |
| [CP scoreboard](../../../fpga/graphic/compact/cp_score.sv) | Eight outstanding groups including the issue register | Compare limits of 4, 8 and 12. The existing four-bit counter can hold 12. Change the limit check and verify every occupancy assumption. |
| [PP adapter](../../../fpga/graphic/compact/pp_texture.svh) | Four managed groups, REMAP takes the general path | Twelve contexts with independent PCs and registers, with a separate admission limit for each retained legacy path. |
| [Texture front end](../../../fpga/graphic/compact/pp_prefetch.svh) | One ordered stream of eight pairs and eight replies | Two sample slots per group and up to 24 private tags. Allow another group's request when this group's coordinates are pending. |
| [Execution](../../../fpga/graphic/compact/cons32_pp.sv) | SAMPLE, GET_ALU, EVALUATE and RETIRE reuse one execution state | Overlap four stages on different groups. Each group has at most one pair in these stages. |
| [REMAP](../../../fpga/graphic/compact/vr_pp.sv#L122) | Local tables accessed by a separate request and reply sequence | Use the same four table copies as the alternate X-stage operation. |
| [Writeback](../../../fpga/graphic/compact/pp_writeback.svh) | Four tags and two output registers on the ordered path | Keep final bytes and mask in each group slot. Commit the oldest eligible group in admission order. |

The proposed fast path covers managed TEX, NOP fetches, integer operations,
REMAP and a single final OUT. Preserve the current arithmetic and constant-span
paths. Keep DST, TILE, SPR, local samples and multiple OUTs on the general path.
Drain before switching paths or modifying program, row uniforms or bindings.

## Two independent decisions on each edge

**Texture selection (T).** Among groups with a free sample slot, pick the oldest
whose next texture coordinates are available. Predecode the next TEX for each PC
so NOPs cost no request slots. Launch at most one four-address vector per clock.
Within a group keep texture requests in program order. Precompute row seeds and
attach exact 52-bit affine numerators to groups at admission, so interleaving
does not step a neighbouring group's coordinates. Retain the full wrap path
for difficult coordinates. Slow wrap can stall this issue path.

**Pair selection (I).** Pick the oldest free group whose current pair has a
matching sample or no fetch. A held group does not prevent selection of a
different ready group. The two selectors may choose different groups, or an
early independent texture and an older pair of the same group. Provide separate
program reads and register operands for these simultaneous operations.

| Edge | Stage | Action in an unstalled execution |
| --- | --- | --- |
| n | I · select | Reserve this group through W. Capture its PC, instruction, sample and mask. |
| n+1 | R · operands | Read the two ALU sources and uniform. Forward the current sample over either matching register. |
| n+2 | X · execute | Evaluate four ALUs or launch four synchronous REMAP reads. Carry the integer results or table byte selectors to W. |
| n+3 | W · retire | Commit both slot effects, update predicate or pending output, advance PC and clear busy. |
| n+4 | Next use | The same group may issue again. A dependent TEX.REG can now read the committed values. |

Use fixed writeback timing for both X paths. If a path needs another register
for timing, retime the other path or reserve the writeback edge explicitly.
Do not allow a late lookup to collide with another group's retirement.

### Chrome title · dependent TEX.REG

In the [AFTERGLOW title](../../../examples/graphics/afterglow/effects.c#L48),
PCs 0 and 1 sample U and V. PC 2 samples the mask and adds the U offset.
PC 3 adds the V offset. PC 4 uses R0 and R1 to address chrome and tests the
mask in R4. PC 5 reads the dissolve field. PCs 6–8 finish the comparison and OUT.

Predecode the last earlier writer of each REG source. A never-written register
reads zero. Wait until both earlier producers retire in **this group**. Capture
the signed coordinates before the fetching pair writes anything, even if its
destination aliases a coordinate register. Include previous FETCH destinations
as producers. Pair order makes the larger producer PC sufficient when both exist.

For the twelve-context model, the first group A follows this trace.

| Clock | Group A | Other work |
| --- | --- | --- |
| 29 | PC 3 retires the final coordinate ADD | Group D issues PC 2. |
| 30 | T selects A's PC 4 lookup | Group C retires PC 2. |
| 31–39 | Chrome request progresses and returns | Other groups retire a pair on each edge. A can also prefetch PC 5. |
| 40 | I selects A's PC 4 with the chrome sample | Group H retires PC 0. |
| 43 | A retires PC 4, writing R5 and updating P | Group H issues PC 1. |

The [current managed cache](../../../fpga/graphic/compact/vr_refill.sv) returns
vectors in acceptance order. Reserve space at T, then push a local tag only
on demand acceptance. It records group ID (4 bits), PC (4), sample slot (1),
format (1) and four nibble selectors (4). A 24-entry FIFO therefore holds
336 payload bits. Pop on DONE and store the unpacked vector in the reserved
slot. Release that slot when I consumes it. No reply READY exists, so a slot
must be guaranteed even if the execution pipeline stops.

### Velvet · REMAP from the same pair's FETCH

The [Velvet shader](../../../examples/graphics/afterglow/effects.c#L88) executes
`TEX.AFF R0 | REMAP R0, R0, 0`, then `NOP | OUT R0`. Use R's forwarded texel as
the index. At X each lane reads its own 256 × 32-bit table RAM at
`{table_id[1:0], index[7:2]}`. Delay `index[1:0]` with the tag and select that
byte at W. Zero-extend the byte into R0. The table uses no managed request.
Configuration writes update all four copies while the array is drained.

For indices 0, 5, 31 and 32, Velvet's table gives 3, 4, 9 and 3.
With all four lanes enabled, the next OUT writes `0x03090403` in lane order.
This tests both same-pair forwarding and the rule that the later ALU write wins.

## Register and port budget

The [C reference](../../../hardware/devices/gfx2_pp_run.c#L64) writes FETCH
before ALU. A single write port cannot sustain two distinct destinations.
Use separate byte-wide FETCH and 32-bit ALU banks. Per logical register, track
zero, FETCH or ALU as the last writer. Mark the ALU last on a tie. Predicate-only
operations and OUT never supersede a FETCH register write. Clear validity and
set P on admission. This preserves zero initialization without clearing RAM.

Each lane needs up to four source reads on a clock with both TEX.REG and an
unrelated two-source ALU operation. One implementation replicates each bank
four times with writes broadcast. For 12 groups × 4 lanes × 8 registers ×
40 bits, this is 15,360 logical data bits or 61,440 replicated bits, plus writer
selection and validity. The 24 reply vectors need 768 data bits. These are
payload counts. RAM geometry, read multiplexers, forwarding, group state,
address multipliers and routing determine the fitted cost.

Keep the [vr_pp boundary](../../../fpga/mister/compact-ports.md#L133) at
149 input and 207 output bits. Inputs are clock/reset (2), issue (45), demand
reply (35) and local reply (67). Outputs are shade status/data (35), demand
(101) and local request (71). The extra group IDs and PC tags stay inside the
adapter. The existing board has one outstanding DDR transaction. This byte-output
pipeline study adds no board pins, shader instructions or external cache tags.
The numerical outputs and download interface in [ADR 0064](../../adr/0064-four-lane-pp-compute.md)
are separate extensions outside this port budget and schedule model.

## How close does the schedule get?

Run `node archive/research/machine-review/proposed-pp-schedule.js` from the root.
The script checks dependency order, available group credits, sample reservations,
writeback and ordered output. It models 4,096 groups of each program in a
continuous draw, including initial fill and final drain. Each row below uses
the proposed pipeline, including the four-context comparison.

| Program | Pairs per group | 4 contexts | 8 contexts | 12 contexts |
| --- | ---: | ---: | ---: | ---: |
| Chrome with TEX.REG | 9 | 0.562 | 0.972 | 0.999 |
| Velvet with REMAP | 2 | 0.348 | 0.695 | 0.998 |
| Synthetic control, one AFF then 15 NOP fetches | 16 | 0.810 | 1.000 | 1.000 |

Values are **modeled vector pairs per clock**. The ten-clock lead assumes
selection at T, coordinate read, normalization and address formation at T+1
through T+3, demand acceptance at T+4, a single-sector hit returning at T+9
and earliest selection at T+10. All groups are available for admission at one
per clock when credit permits. After the final W, allow one clock to offer
a band write, one to acknowledge, one to report DONE and two more to enqueue
and admit a replacement. Each selector sees newly freed state on the next edge.

The short shader determines the proposed context count. At best Velvet admits
a group at 0, selects its texture at 1, issues at 11 and 15, retires at 14 and
18, writes at 19 and admits a replacement at 23. Two pairs per 23 clocks of
credit occupancy require at least 12 credits to sustain one per clock. With
eight, the corresponding ceiling is 16/23. The longer title amortizes more of
that latency. Changing the assumed lead to 16 clocks drops the twelve-context
rates to about 0.967 and 0.826 respectively.

These are idealized schedules. The model omits pixel values, real bank conflicts,
cache misses, affine row setup, memory contention, configuration and band changes.
It supplies no frame-time or FPGA timing prediction. A miss can block subsequent
cache hits. Only groups with already available operands can keep retiring then.

## Ordering, faults and validation

- Hold valid requests and all payload bits stable until accepted. Keep the
  last enabled output bytes private. Offer only the oldest group's masked band
  write. Complete an empty mask in order. Report DONE only after a successful
  write reply or an ordered skip. Stall admission when the group ring is full.
- A demand fault can now belong to a younger group while an older group still
  needs a texture. Mark the failing group, stop admission, suppress its output
  and all younger outputs, and finish older groups first. Drain or discard
  younger responses by tag. The current cache parks in FAILED. **This needs
  an explicit recovery path inside vr_refill** to report the failed vector
  once, preserve queued requests and service any remaining older reads before
  the PP reports a single terminal fault and parks until reset. A permanently
  blocked backend cannot guarantee that drain. Test this case before enabling
  cross-group request reordering. Synchronous reset clears all tags and valids.
- Compare ordered band writes, byte masks, fault order and final VRAM against
  build 51 and the C model. Exercise aliases, zero registers, all four tables,
  partial masks, delayed replies, invalidations, faults during a stalled output,
  row changes, FENCE and ENDB. Recheck the compact failed-PC rule at detection.
- Replay opening and Velvet with counters for retired pairs, idle reasons,
  split vectors and output stalls. Compare eight and twelve contexts with
  realistic DDR delays. Fit both on the complete Cyclone V design at 64 MHz.
  [Build 51](../compact-v2-texture-pipeline.md#full-board-fit) had +0.223 ns
  worst setup slack. Check selector and register routing, M10Ks, ALMs, DSPs
  and every timing corner before choosing the hardware configuration.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
