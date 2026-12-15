<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# 0064. Keep four PP lanes and make numerical results reusable

**Proposed · 16 December 2026 · MiSTer compact V2**

## Context

The [current PP](../research/machine-review/compact-pp.md) already has eight
32-bit registers and a predicate per lane. Its indexed output saves only the
low byte. A dependent texture fetch can leave the execution unit waiting,
and a local table lookup takes the general path. A second draw can already
[sample an offscreen byte surface](../../spec/devices/mister-compact-v2.md#persistent-surfaces).
The CPU can [upload](../../spec/devices/mmio-v14-upload.md) data but has no
corresponding stream for reading those results.

## Proposed decision

Keep one four-lane SIMD array. Interleave independent groups, use the existing
REMAP memories for programmable functions and let a dispatch preserve 8, 16
or 32 bits per result. Use VRAM as the handoff point for another draw, the
display or a bounded CPU download. Keep the CP responsible for ordering and
the blitter responsible for band export.

[Open the full-size block diagram](../research/machine-review/pp-compute.svg) ·
[Pipeline timing](../research/machine-review/proposed-pp.md) ·
[Current graphics system](../research/machine-review/compact-graphics.md)

![Proposed four-lane PP with tagged texture inputs, function tables, ordered numerical output, palette scanout and CPU readback](../research/machine-review/pp-compute.svg)

This record allocates no opcodes, descriptors or MMIO addresses. Names below
describe proposed operations. Existing programs keep their [instruction
semantics](../../spec/graphics/pixel-processor-v1.md), architectural charges
and error rules under the [V2 contract](0059-hardware-canonical-v2.md).
New operations require an advertised capability and corresponding specification,
C model, RTL and [SDK](0063-v2-graphics-sdk.md) changes before use.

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

The [schedule model](../research/machine-review/proposed-pp-schedule.js)
gives 0.999 pairs/clock for AFTERGLOW chrome and 0.998 for Velvet with
twelve contexts and a ten-clock hit lead. It excludes cache misses, wider
stores and readback. These figures describe the schedule only.

Before acceptance, compare eight and twelve contexts on the complete 64 MHz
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
