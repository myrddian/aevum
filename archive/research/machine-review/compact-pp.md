<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Inside the four-lane pixel processor

[Full-size block diagram](compact-pp.svg) · [Graphics subsystem](compact-graphics.md) ·
[PP instruction set](../../../spec/graphics/pixel-processor-v1.md) ·
[Compact MiSTer profile](../../../spec/devices/mister-compact-v2.md)

For the design study that interleaves groups around TEX.REG and REMAP, see
[the proposed PP pipeline](proposed-pp.md).

![One program counter, a sampler and ALU per lane, shared memory ports and packed band output](compact-pp.svg)

Build 51 (`33b5caff`) uses **one SIMD array at 64 MHz**. Group `g` covers four adjacent
pixels at x coordinates `4g` through `4g + 3` on one row. The lanes share a program
counter, uniforms and surface bindings. Each lane has its own coordinates, eight 32-bit
registers, predicate, ALU and output byte. The vertical lines in the diagram collect
distinct fields of one vector. Each sample returns to the lane that requested it.

## How a program word moves through the engine

The [adapter](../../../fpga/graphic/compact/vr_pp.sv) takes a 45-bit issue word from
the CP through a [registered receive port](compact-cp.md#registered-pp-receive-port).
Both the current word and the spare retain their own execution schedule.
For a GROUP the 42 payload bits hold group X (8), row Y (12), coverage (4),
band word index (14) and final PC (4). The adapter retains the band address while the
[engine](../../../fpga/graphic/compact/cons32_pp.sv) works on the pixels. CONFIG loads
the program, uniforms and bindings separately. ROW returns a 32-bit word to the CP.

The engine reads the 32-bit FETCH and 32-bit ALU slots together. **FETCH takes effect
first.** For example, a pair can sample into R0 and use that new R0 as an ALU input.
A register-relative texture lookup uses the coordinate registers from before the pair.
The compact implementation replicates each lane's register storage for two reads.
FETCH and ALU writes use that lane's single logical write port on different edges.
A new group reads zero from unwritten registers and begins with all predicates set.

### Three schedules on the same hardware

| Schedule | Eligibility and work in flight | Where it waits |
| --- | --- | --- |
| [Arithmetic](../../../fpga/graphic/compact/pp_arithmetic.svh) | No fetch or REMAP and one final OUT. Read pair → read operands → evaluate → write back or export. Two forwarding paths supply recent results. | A blocked result freezes the arithmetic pipeline. |
| [Managed TEX](../../../fpga/graphic/compact/pp_texture.svh) | Only managed TEX fetches, no REMAP and a single final OUT. Up to four groups occupy the adapter. The [prefetch queues](../../../fpga/graphic/compact/pp_prefetch.svh) hold eight instruction pairs and eight replies. | The oldest pair waits for its matching sample. Register-relative coordinates wait for prior writes. |
| [General](../../../fpga/graphic/compact/cons32_pp.sv) | Local TEX, TILE, SPR, DST, REMAP and programs with multiple exports. An independent address can advance while an older pair executes. | Map dependencies, register reads and a held request can delay handoff. DST requires the original band word before launch. |

The [CP scoreboard](../../../fpga/graphic/compact/cp_score.sv) counts up to eight
groups across the issue and completion path. Its count, the four managed groups and
the eight pair records measure different things. Each issued group covers at most
four pixels.

### General sampler sequence

The front and execution state machines can advance together. This is the route for a
normal textured pair, with optional stages shown in brackets. States can take multiple
clocks while waiting for a grant or response.

```text
DECODE → SEED → [MULTIPLY ↔ ACCUM → SPREAD] → NORMALIZE → [wrap] → ADDRESS
                                                                     │
                                          TEX_ADDR / SPR_ADDR / MAP_ADDR
                                                       │
   ┌─────────── TILE_ADDR ← map entry ─────┐           │
   ↓                                       │           │
REQUEST ←──────────────────────────────────┼───────────┘
   └──────────→ RESPONSE ──────────────────┘
                   │ texel
                   ↓
                SAMPLE → GET_ALU → EVALUATE → RETIRE → next pair or RESULT
                   └──── direct OUT of the last sample ────────────→ RESULT
```

- The [sampler](../../../fpga/graphic/compact/pp_sampler.svh) selects linear, affine or
  register coordinates. Affine setup reuses a multiplier for four signed terms. It can
  reuse a 52-bit seed for the same group or step it for an adjacent group on the row.
- A TILE map reply supplies tile number, flips and palette bank. Only then can
  `TILE_ADDR` form the texel offsets. Both requests use the same engine interface.
- The [ALU](../../../fpga/graphic/compact/pp_alu.svh) operates on lane operands.
  Comparisons update the predicate. REMAP takes an extra lookup through a private
  per-lane table in the adapter. A final OUT that directly consumes a sample can
  bypass the ordinary operand and evaluation stages.
- For a register-only program, the adapter can fold the last OUT into its immediately
  preceding producer. With ready memory the [vector test](../../../fpga/test/compact/pp_vector_test.sv)
  expects consecutive group writes for `LDX R0` followed by `OUT R0`. That cadence
  applies to this short program after pipeline fill.

## How the lanes reach TRAM

The engine sends a kind, binding, four-bit lane mask and four 24-bit offsets.
The adapter checks each offset against its binding and adds the surface base.
The engine accepts 64 bits of response data with four presence bits. The adapter
uses two paths into [vr_scratch](../../../fpga/graphic/compact/vr_scratch.sv).

| Path | Request and return | Destination |
| --- | --- | --- |
| LOCAL input | Four 16-bit local byte addresses, up to four bytes returned | [64 KiB input TRAM](../../../fpga/graphic/compact/cons32_input_tram.sv) |
| LOCAL map | Four aligned halfword reads, up to four 16-bit entries returned. An odd base needs two reads and a merge. | [16 KiB map RAM](../../../fpga/graphic/compact/risk_mapram.sv) |
| DEMAND | Four 24-bit VRAM byte addresses, up to four bytes per reply. A managed map entry takes two byte vectors. | [Input cache](../../../fpga/graphic/compact/vr_refill.sv) sharing the 64 KiB input store. A miss fetches a 128-byte sector via the fabric. |
| LOCAL band | A 14-bit word index selects bank and offset. DST reads 32 bits. OUT supplies 32 bits with four byte enables. | [Two 32 KiB output bands](../../../fpga/graphic/compact/risk_bands.sv) |

**Bank conflicts depend on addresses.** In explicit input TRAM, physical byte offsets
0, 1, 2 and 3 select four different slices and can issue together. Offsets 0, 8, 16
and 24 select different rows in slice zero and need four bank issue cycles. Four
lanes reading offset zero share a single read. These are bank operations, excluding
adapter, arbitration and refill latency.

**Writeback stays in order.** OUT updates a lane only when coverage and its predicate
are both set. The last enabled OUT wins for that lane. The
[writeback logic](../../../fpga/graphic/compact/pp_writeback.svh) holds the band
index with the output bytes and enables. An empty mask completes without a write.
The blitter can read the other bank during a PP write. At ENDB the blitter packs
the finished band for VRAM. The PP has no direct DDR3 port.

## Trace one TILE / OUT pair

The [managed PP test](../../../fpga/test/compact/managed_pp_test.sv) sets the map
base to `0x01FF`. All four lanes ask for the same entry. The low byte `01` and high
byte `A0` span two 128-byte sectors. Together they select tile 1 and palette bank A.
Tile 1 begins at `0x1000 + 32 = 0x1020`.

| Lane | Byte offset in VRAM | Packed byte | Selected nibble | OUT |
| --- | --- | --- | --- | --- |
| 0 | `0x1020` | `21` | Low · 1 | `A1` |
| 1 | `0x1020` | `21` | High · 2 | `A2` |
| 2 | `0x1021` | `43` | Low · 3 | `A3` |
| 3 | `0x1021` | `43` | High · 4 | `A4` |

Lane 0 occupies the low byte. The band receives **`0xA4A3A2A1`** with mask `1111`.
The fixture expects three demand vectors on every draw. The first draw needs three
sector reads, the second needs zero. Replacing the packed texels with `65 87` through
the fabric invalidates one sector. The following draw needs one refill and produces
`0xA8A7A6A5`. These are test expectations, not board measurements.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
