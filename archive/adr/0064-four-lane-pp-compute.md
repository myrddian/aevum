<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# 0064. Keep four PP lanes and make numerical results reusable

**Accepted · 16 December 2026 · MiSTer compact V2 · PP64**

The [implementation contract](../../spec/graphics/pp-compute.md) defines
the command encodings, capabilities and result stream. See the
[measurements and qualification status](../research/machine-review/pp-compute-results.md)
for the compact implementation.

## Context

The [earlier PP](../research/machine-review/compact-pp.md) has eight
32-bit registers and a predicate per lane. Its indexed output saves only the
low byte. A dependent texture fetch can leave the execution unit waiting,
and a local table lookup takes the general path. A second draw can already
[sample an offscreen byte surface](../../spec/devices/mister-compact-v2.md#persistent-surfaces).
The CPU can [upload](../../spec/devices/mmio-v14-upload.md) data but has no
corresponding stream for reading those results.

## Decision

Keep one four-lane SIMD array. Give it **256 instruction pairs, two levels
of bounded loops and 16 registers per lane**. Interleave independent groups,
use the existing REMAP memories for programmable functions and let a dispatch
preserve 8, 16 or 32 bits per result. Use VRAM as the handoff point for
another draw, the display or a bounded CPU download. Keep the CP responsible
for ordering and the blitter responsible for band export.

[Open the full-size block diagram](../research/machine-review/pp-compute.svg) ·
[Pipeline timing](../research/machine-review/proposed-pp.md) ·
[Earlier graphics system](../research/machine-review/compact-graphics.md)

![Four-lane PP with tagged texture inputs, function tables, ordered numerical output, palette scanout and CPU readback](../research/machine-review/pp-compute.svg)

The PP64 reference uses eight groups and 64 KiB of shared input TRAM.
The [compute contract](../../spec/graphics/pp-compute.md) defines the
instruction fields, descriptors, capabilities and MMIO addresses.
Existing instructions retain their [semantics](../../spec/graphics/pixel-processor-v1.md)
under the [V2 contract](0059-hardware-canonical-v2.md). Rebuild guest
programs that allocate the expanded [PPProgram](../../spec/abi/libpp-v1.md).

## Keep repeated work in one group

A filter can visit a row of texels in an inner loop and advance to the next
row in an outer loop. Each lane keeps its coordinates, weights and partial
sums until the kernel finishes. A 16 × 16 filter visits 256 taps with one
copy of the tap code and can write a single result per lane. This saves
program storage and intermediate surface traffic. Every iteration still
consumes execution time.

| Resource | Limit | Scope |
| --- | --- | --- |
| Program | 1–256 pairs of 32-bit FETCH and 32-bit ALU | One shared 2 KiB store with independent reads for T and I |
| Control | 8-bit PC and two loop frames | Private to each group, shared by its four lanes |
| Registers | R0–R15, 32 bits each | Private to each lane, zeroed on group admission |
| Repeat count | 1–256 iterations per loop | Fixed in the program and independent of lane predicates |

Load and validate the program once while the array is drained. Reuse it
across draws until replaced. The [command format](../../spec/graphics/command-list-v1.md)
has room for an eight-bit length minus one in PROG alongside the starting
slot. A full program occupies 32 descriptor slots. Check the entire extent
before loading. Keep the existing encoding for short programs. An extended
format can carry the high bits of all six register selectors in the reserved
FETCH bits, including ALU operands paired with a NOP fetch. Preserve the
16-bit immediate and reject extensions without the advertised capability.

Use structured `REPEAT` and `ENDREP` pairs. Each occupies one program slot.
On entry save the body start and remaining count. At `ENDREP` retirement,
repeat from the body start if another iteration remains, otherwise pop the
frame and continue. Re-entering an inner loop reloads its count. Preserve
registers and predicates across iterations. All lanes follow the same PC.
Exclude arbitrary jumps, calls and data-dependent exits. Keep the single
final numerical output outside both loops.

Reject empty, unmatched or over-nested loops before execution. Compute the
expanded pair count recursively. A loop with count `n` and expanded body
length `b` costs `1 + n × (b + 1)` pairs including its control instructions.
Use that count in place of N in the [group charge](../../spec/graphics/pixel-processor-v1.md#fetch-charges).
Use checked wide arithmetic for the whole draw. At slot 255, resolve any
loop back edge before testing for completion. Falling through the last
slot finishes the group without wrapping to slot zero.

## Keep ready groups moving

Start with twelve group contexts per draw. Raise the [CP scoreboard](../research/machine-review/compact-cp.md)
limit from eight to twelve including the issue register. Each context has its
own PC, coverage mask, four sets of lane state, two reserved sample slots and
a pending result. Keep one executing pair per context. Drain before changing
programs, uniforms, bindings or paths. Keep the general path for DST, TILE,
SPR, local sampling and multiple OUTs.

| Stage | Work on an unstalled clock |
| --- | --- |
| T · independent texture issue | Pick a group with space for a sample. Issue LIN or AFF early. For TEX.REG, wait for both earlier coordinate writers in that group to retire, then capture the old coordinates. Tag accepted requests by group, PC and slot. |
| I · select | Choose the oldest ready pair with its sample or a NOP fetch. T may be serving a different group. |
| R · read | Read operands and forward this pair's fetched byte to either matching ALU input. |
| X · execute | Run four integer ALUs or issue four synchronous local table reads. |
| W · retire | Commit FETCH and ALU writes, with ALU winning on alias. Update P, result and PC. The next clock can use this group's new state. |

The target is one **vector pair** per clock after fill. A nine-pair shader
still needs nine retirements per four pixels. A miss can block the ordered
cache stream. Other groups can execute while their operands are ready.
Retire pairs across groups out of order, but write completed groups to the
band in admission order. Return credit only after the last band reply or
an ordered skip. An occupied result slot must survive backpressure.

For the first implementation, stop each group's texture lookahead at loop
control pairs. Restart at the resolved PC after retirement. This keeps a
sample from an earlier iteration from matching a later visit to the same PC.
Use eight-bit PCs in sample tags and dependency tracking. A TEX.REG at the
start of an iteration sees the preceding iteration's committed coordinates.
Other groups can keep issuing while one group resolves a loop boundary.

## Use tables as functions

Keep four 256-byte tables T0–T3, replicated once per lane (4 KiB total).
REMAP uses the low byte of its source and returns a zero-extended byte.
Keep descriptor RTAB. Add a CP load of 256 bytes from a checked VRAM range
into one table across all copies, with the array drained. Wait for completion
before issuing users. Larger functions use managed TEX.REG through the
64 KiB input TRAM and share 128-byte refills with ordinary textures.

For example, precompute a signed I4 product table. Encode each operand in
two's complement and index with `((a & 15) << 4) | (b & 15)`. All 256 products
fit in signed I8. Sign-extend the returned byte with SHL 24 then SAR 24 before
further signed arithmetic. A custom four-bit encoding can use the same scheme
if its author defines scaling, rounding and overflow.

Keep 32-bit integer operations and the unsigned low-half multiply MUL16.
Defer packed I4/I8/I16 arithmetic and native four-bit floating point. They
need separate lane, carry and precision rules. A lookup here produces one
value per physical lane.

## Preserve numerical results

Keep indexed OUT and its predicate. Add a numerical dispatch with one final
unconditional output per active element across a full rectangle. Store the
low bits in little-endian lane order. Use a role-zero allocation disjoint
from inputs, both raster pages and other live resources. Validate the entire
extent with checked arithmetic. No uncovered element may expose old band data.

| Result | Bytes per four elements | 32-bit band writes | Rows per 32 KiB bank at width 640 |
| --- | ---: | ---: | ---: |
| Indexed or numerical 8-bit | 4 | 1 | 51 |
| Numerical 16-bit | 8 | 2 | 25 |
| Numerical 32-bit | 16 | 4 | 12 |

Use a word-aligned base and stride. Round the scratch row size up to four
bytes and fit whole rows per band. Extend row-byte counters for up to 4,096
bytes at 1,024 elements. Mask unused tail bytes and preserve VRAM padding.
[Automatic ENDB](0058-compact-band-output.md) drains each finished bank.
The PP may fill the other bank when the scoreboard permits. A full result
queue stalls issue. Wider output increases both band traffic and DDR demand.

## Consume the same allocation

- **Another pass.** After ENDB and FENCE, invalidate stale managed reads.
  Bind the result as an 8-bit managed view with the original byte stride
  and width in bytes. Reconstruct a wide element using two or four TEX.REG
  samples at `x * element_bytes + i`, shifts and OR. Account for those pairs
  in the program budget. Write indices or numbers to a separate destination.
- **Display.** Only flip indexed raster pages. Upload multiple palettes once.
  Let the CP reference a 1,024-byte palette or a 64-byte bank of 16 entries
  in VRAM. Load 24-bit RGB from each 32-bit word into an inactive palette.
  For a bank update, copy the active base first and patch the selected bank.
  Serialize base MMIO edits and pending loads. Publish atomically at guest
  blank with the matching raster or alone for a palette-only change. Discard
  failed changes. Keep Copper row overrides separate from base colours and
  all display colours separate from REMAP.
- **CPU.** Use a one-shot job with a completion token, independent of frame
  replay, publication and flips. Signal success after the final ENDB bridge
  reply and outstanding work drain. A failed job invalidates its results.
  Preserve existing frame submissions and [bridge ordering](../../spec/devices/mister-compact-v2.md#graphics-submission-and-errors).

For readback, the graphics owner presents the token and a subrange of a
completed numerical result. Check the owner epoch, bounds and generation.
Lock the source against reuse and writes. Read visible bytes in row order,
skip padding and return packed little-endian words through a new MMIO FIFO.
Zero unused bytes in the last word. Expose available words, remaining bytes
and errors. An empty pop returns Busy. The CPU copies words to guest RAM.

Reserve FIFO space before issuing reads. Stop on full without holding the
fabric. Keep producer completion distinct from a fully drained download.
On abort, fault, release or [handoff](0062-compact-raster-handoff.md), discard
buffered data and drain outstanding replies before reuse. Reset clears tags
and validity. Apply the same range and lifetime checks to CP table and palette
sources. Preserve [device-local backpressure](0053-compact-isolation.md).

### Worked example

Pack two I4 inputs into each texel. For −3 and 5 the texel is `0xD5`.
The first pair fetches that byte and uses REMAP to read `0xF1` (−15).
Sign-extend it, add a uniform bias of 300 and store 285 as the two bytes
`1D 01`. After the fence, a second pass can reconstruct 285, shift right
by one and emit palette index 142 for a heat map. The CPU can instead
download the original two bytes after job completion, even if the display
palette has changed.

## Consequences and validation

Adding lanes would increase simultaneous texture and output demand. The
four-lane design spends resources on context storage, selection and register
ports instead. Local tables avoid repeated DDR reads. Sending a complete
640 × 480 × 32-bit surface back costs 307,200 MMIO data reads. Keep large
intermediates in VRAM and download small result sets when possible.

The [pipeline study](../research/machine-review/proposed-pp.md) sizes the
original 16-pair, eight-register design. At twelve contexts, R0–R15 require
3 KiB of architectural state across 48 lanes. With the study's split FETCH
and ALU banks and four read copies, the data alone occupies 15 KiB. Measure
the cost of the extra ports, forwarding, loop state and wider tags in the fit.

The [schedule model](../research/machine-review/proposed-pp-schedule.js)
gives 0.999 pairs/clock for AFTERGLOW chrome and 0.998 for Velvet with
twelve contexts and a ten-clock hit lead. It excludes loop boundaries,
cache misses, wider stores and readback. These figures describe the schedule only.

Compare nested loops with an unrolled reference for a small filter and
check the 16 × 16 case against the C model. Exercise lengths 16, 17 and
256, counts 1 and 256, a rejected third level, R7/R8 and R15 forwarding,
and loop-carried TEX.REG dependencies under stalls. Verify the expanded
charge, final output and rejection of malformed programs before any writes.

Compare eight and twelve contexts on the complete 64 MHz
Cyclone V design. Measure stalls by cause, DDR traffic, download throughput,
frame time, resource use and timing slack. Replay AFTERGLOW and compare
ordered outputs with the C model. Test all I4 products, aliases, partial rows,
palette swaps, aborts, stale tokens and concurrent scanout. Require the
[refill fault recovery](../research/machine-review/proposed-pp.md#ordering-faults-and-validation)
that lets older groups finish when a younger request faults. Suppress failed
and younger results and report the terminal engine fault once.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
