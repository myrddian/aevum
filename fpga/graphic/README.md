<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Intro to V2 and Architecture

For the implemented MiSTer compact profile, see the [graphics block diagram](../../archive/research/machine-review/compact-graphics.svg),
[CP, PP, blitter and memory interfaces](../../archive/research/machine-review/compact-graphics.md),
[CP decode and dispatch](../../archive/research/machine-review/compact-cp.md)
and [four-lane PP pipeline](../../archive/research/machine-review/compact-pp.md).
The general V2 design below includes features outside that profile.
The [four-lane compute proposal](../../archive/adr/0064-four-lane-pp-compute.md)
describes a possible extension to compact V2.

Graphics V2 renders a command list into private video memory. The CPU submits work,
the command processor (CP) orders it, and one programmable pixel processor (PP) array
shades four pixels at a time. The display refreshes independently of rendering.
This is a starting reference for MiSTer RTL. The [compact V2 board](../mister/README.md#compact-v2) selects the single-raster implementation in `compact/`.

Read the [FPGA rules](../AGENTS.md), [machine diagrams](../../archive/research/machine-review/README.md)
and [V2 block map](../../archive/research/graphics-v2-rtl-map.md). Implement the observable
contract in [MMIO v14](../../spec/devices/mmio-v14.md) with the timing and dispatch
overrides in [ADR 0038 §§12–13](../../archive/adr/0038-graphics-v2-contract.md).
Use C to check results and ordering. Choose hardware from the available ports, cycles and area.

## Follow one submission

```text
CPU  A[31:0]  W[31:0]  R[31:0]  BE[3:0]
  |
  +-- upload --> FIFO 16 x 32 --> drain ----------------------> VRAM
  |
  +-- COMMIT --> slots A / B --> validate --> CP (32-bit commands)
                                               |
                +------------------------------+----> blitter <--> VRAM
                |                                        ^
            DRAW / DRAWD                                 |
                +--------------+                         |
                               v                         |
VRAM --> input / map TRAM --> PP (4 lanes)               |
                                  |                      |
                              DST / OUT                  |
                                  v                      |
                           band 0 / 1 ------ ENDB -------+

finished result --> VBlank selection --> compositor --> display
                                              ^
                  VRAM pages, Copper, glyphs, text
```

**Keep A[31:0] through arbitration, waits, decode and faults.** The 24 low bits
alone alias the graphics windows with RAM. Narrow only a selected device's local index.
The [bus map](../../spec/bus/memory-v9.md#graphics-block-ram-window) exposes the
following CPU byte addresses. VRAM itself has no CPU mapping. On a 16 MiB machine,
`0x00260000` selects guest RAM and `0xF0260000` selects descriptors.

| Base | What crosses the boundary |
| --- | --- |
| `0xF005C300` | V2 control and status, aligned 32-bit accesses |
| `0xF0260000` | Writable descriptor bank, 256 slots × 16 words |
| `0xF0264000` | Writable command bank, 1,024 words |
| `0xF0270000` | 64 KiB write-only [upload aperture](../../spec/devices/mmio-v14-upload.md). OPEN selects the destination. FIFO pushes advance it in order. Respect 64 KiB page locks. |

1. **Submit.** The CPU builds B while A executes. COMMIT freezes B for validation.
   Reject an invalid list whole. Keep A intact. With both slots occupied, the producer
   waits or takes the busy response. There is no third list bank.
2. **Execute.** The [CP](../../spec/graphics/command-list-v1.md) owns list state, transfers
   and band replay. FILL, COPY, LINE and EXPAND use the blitter. LIBG2 text can therefore
   leave the PP idle. Preserve command order, byte hazards and FENCE. SIGNAL is reserved.
3. **Shade.** Each [PP program](../../spec/graphics/pixel-processor-v1.md) has 1–16 words
   of FETCH32 + ALU32. Each lane has eight 32-bit registers, predicate P and two signed
   52-bit affine numerators. Read old REG coordinates, then forward FETCH to the same
   word's ALU. TILE needs its 16-bit map entry before the texel. DST sees the original
   band byte. Commit the last enabled OUT per lane as a 32-bit word with four enables.
4. **Store.** Clip each draw to its band. Alternate two output buffers of at least
   32 KiB each. ENDB stores the visible rows to VRAM. Preserve padding rules and
   contents between uses. Reuse a buffer only after its previous reader is finished.

## Two independent switches

| Event | Owner and action |
| --- | --- |
| Dispatch | Start an eligible queued list on any edge. Increment FRAME_STARTED and raise IRQ 9. Only implicit persistent replay waits for refresh. |
| END | CP stops issuing. Stay RUNNING while work drains, writes lack visibility or the completed-result latch is occupied. |
| COMPLETE | After successful drain, save six resolved display words, commit stamp and valid state. Release the consumed slot and select the next eligible list. COMPLETE can be transient. |
| VBlank | Raise IRQ 6 every refresh. Publish at most one ready result, including a completion on this edge. Otherwise repeat the front. Publication increments FRAME_PUBLISHED and raises IRQ 10 even without a page flip. |

Raster and scene each have front and back pages. Apply a submission's selected flips
atomically. A free list slot says nothing about a writable VRAM page. Protect both scanned and
completed pictures. Stall a conflicting writer until release. Never recover display
state from a slot the CPU may already have overwritten. A fault cannot publish.

RTL reads COMMIT_COST, FRAME_COST and FRAME_REMAINING as zero. Omit cost-only
refusals, countdowns and predictive clock holds. Keep all other validation.
[Measure](../../docs/fpga-and-verification.md#graphics-v2-frame-timing) actual start,
drain and publication timestamps in verification or debug logic.

## What to try first on Cyclone V

VRAM is at least 16 MiB. DDR3 peak bandwidth says little about first-beat delay.
The [compact input cache](../../archive/research/compact-v2-input-cache.md)
shares 64 KiB with explicit scratch. Its 128 lines form 64 two-way sets.
Each 512-byte line has four independently valid 128-byte DDR sectors.
The PP groups four byte addresses by sector and waits for any missed sectors. Under
[ADR 0041](../../archive/adr/0041-managed-tram.md), a managed LOAD is a hint.
Dropping every hint must still yield coherent VRAM samples. An explicit scratch
LOAD copies bytes that survive later source changes. Budget for simultaneous use
or bypass managed storage. The simulator's two-way cache grants no extra physical RAM.

Budget **184 KiB of logical storage** for the minimum TRAM (64 + 16 + 2 × 32 KiB)
and both list slots (2 × 20 KiB). Add tags, FIFOs, display memories and any replication
separately. Check RAM geometry before coding a bank as a register array.

The following are **simulation candidates**, pending fit and timing measurements.

| Resource | First comparison |
| --- | --- |
| Input ≥64 KiB | Four logical banks split into eight byte slices. Select by local byte `A[2:0] XOR A[8:6]`. |
| Map ≥16 KiB | Four 16-bit banks. Select by local byte `A[2:1] XOR A[7:6]`. |
| Refill | One read and one write per slice or bank. Fetch one 128-byte sector, 16 × 64-bit beats. Resume after all requested beats are visible. |
| One PP array | Rotate groups per word. Compare two groups for a one-cycle read and three for a two-cycle read. Keep one launch path and one four-lane ALU. |

The [group experiment](../../archive/research/perf-log.md#pp-groups-in-flight) reduced
two-cycle PP service from 220.37M to 122.45M clocks with three groups. A fourth saved
0.4% more. The replay knows misses in advance. Real hardware must hold younger work
safely on a late miss. These figures predict neither FPS nor ALMs.

**First verification slice.** Follow the [masked TEX → KEY → OUT example](../../archive/research/machine-review/pixel-processor.md#trace-before-fitting)
with a delayed reply. Then hold the last band write across VBlank and confirm that the
old picture repeats until publication is safe. Check [cache coherence](../../tests/components/gfx2_cache_test.c)
and [publication](../../tests/components/gfx2_publish_test.c). Before adding ports,
write the handshake and bit budget. Check inferred M10Ks, fitted ALMs, DSPs and slack
on the shared device. Keep the [benchmarks](../../spec/abi/gfx-profile-v1.md#offline-pp-group-replay)
outside correctness tests.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
