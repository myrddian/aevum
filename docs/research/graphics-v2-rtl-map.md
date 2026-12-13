<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Graphics V2 from contract to RTL

2026-12-13. The diagrams show the implemented simulator handoff (§13) and proposed RTL.
The Phase 1 measurements predate the change. The C array offsets preserve snapshot
layout. Only two slots contain lists. The intervening padding and host copy operation
are simulator details. RTL needs a six-word presentation descriptor, stamp and valid bit.

## Frame and memory paths

```mermaid
flowchart TB
    CPU[CPU] -->|write free slot| BANK[(A and B · lists and descriptors)]
    CPU -->|COMMIT| SEQ[Two-slot list controller]
    SEQ -->|slot available| CPU
    SEQ -->|start IRQ 9| CPU
    SEQ -->|select executing slot| BANK
    BANK -->|active list and descriptors| CP[Command processor]
    CPU -->|write-only upload window| FIFO[(16-word FIFO)]
    FIFO --> DRAIN[Upload drain] --> VR[(VRAM)]
    CP -->|transfer commands| BLIT[CP blitter]
    BLIT <-->|copies and raster operations| VR
    BLIT -->|explicit LOAD| IN[(Input TRAM and map scratch)]
    CP -.->|optional managed LOAD| CACHE[Read-only input and map caches]
    VR -->|demand fills| CACHE
    CACHE -->|managed samples and row overrides| PP
    IN -->|STORE| BLIT
    CP -->|program, uniforms, clipped DRAW| PP[One four-lane PP]
    IN -->|samples and row overrides| PP
    PP <-->|OUT and DST| OUT[(Two output band buffers)]
    OUT -->|ENDB or STORE| BLIT
    BLIT -->|band store| VR
    CP -->|end of issue| DONE[Completion after all work drains]
    PP -->|finished| DONE
    BLIT -->|writes visible| DONE
    DONE -->|release slot and select next| SEQ
    DONE -->|finished pages and fence| READY[Presentation state]
    READY --> FLIP[Display latch]
    VB[VBlank] --> FLIP
    VB -->|IRQ 6| CPU
    FLIP -->|publication IRQ 10| CPU
    FLIP -->|release protected page| VR
    FLIP -->|front selection| COMP
    VR -->|published pages| COMP[Compositor]
    COP[Display Copper] -->|per-row state| COMP
    TEXT[Text and glyph planes] --> COMP --> VIDEO[Display]
```

A CPU upload reaches VRAM through a FIFO. A scratch LOAD copies bytes.
A managed LOAD may warm a line. The PP can fetch with every hint omitted.
LIBG2 TEXT lowers to CP EXPAND
and can do substantial work with the PP idle. The scanout text plane is a separate path.
For clarity the diagram omits MOVE within TRAM, display bindings and upload page interlocks.

### Two independent decisions

| Controller | Trigger | Action when ready | Otherwise |
| --- | --- | --- | --- |
| List | COMPLETE | Switch from A to committed B and return A to the CPU | Release the finished one-shot slot and accept work when ready |
| Display | VBlank | Flip to a completed picture | Repeat the current front pages |

Explicit submissions dispatch independently of VBlank. Only implicit replay of a
persistent list is paced by refresh. The display selector reads the saved result.
Save the completed picture's page references, flip mask and fence before the CPU
can overwrite that slot. Track page protection at the memory ports. A blocked
write cannot justify holding the previous list slot. The two lists, two display pages
per layer and two output TRAM band buffers are independent resources.

The simulator lets charged time elapse while a page is protected. It applies the
deferred memory effects after the flip. This optimistically overlaps the whole wait.
RTL must preserve both pictures and account for actual write acceptance and drain.

## One PP and the observations

See the [pixel processor diagram](machine-review/index.html#pixel) and
[implementation references by function](machine-review/pixel-processor.md)
for the fetch, arithmetic and band-write paths.

```mermaid
flowchart LR
    D[Clipped rectangle] --> G[Row and group issue]
    R[(ROWTAB)] -->|row uniforms| G
    P[Program of up to 16 words] --> G
    G -->|four-lane mask| F[FETCH slot]
    G --> A[ALU slot]
    M[(Map RAM)] -->|TILE| F
    I[(Input TRAM)] -->|TEX / TILE / SPR| F
    B[(Band buffer)] -->|DST before run| F
    F -->|same-word operand| A
    F --> L[Lane registers and predicate]
    L --> F
    L <--> A
    A -->|predicated OUT| B
    G -.->|groups and slots| H[Host capture]
    F -.->|addresses| H
    A -.->|writes| H
    H -.-> S[Offline schedule estimates]
```

The slot pair defines what a lane observes, including FETCH forwarding to its own ALU.
It does not prescribe a combinational memory-to-ALU path. The dotted paths end in host
software. The profiler, address tags, JSON, scheduler and timeline generator consume no RTL.

## TRAM cache prototype for one PP

[Live measurements](perf-log.md#two-way-managed-tram) compare direct mapping
and two-way LRU at **128 bytes per line**. The simulator defaults to two ways.
Input and map have separate tags. Minimum models 64 and 16 KiB respectively.
Demand reads work with every hint ignored. The diagram leaves shared data
RAM, uncached fallback and port scheduling open.
[ADR 0041](../adr/0041-managed-tram.md) describes the simulator boundary.

At 16 MiB VRAM, a block address is 17 bits. Two ways give 256 input sets
and 64 map sets. Store 9 and 11 tag bits respectively, plus a valid bit per
line and a replacement bit per set. That is 6,976 logical bits versus 6,016
direct. Keep the data stationary. The C model reorders tag words to encode
recency in snapshots. In RTL update a single bit for a demand access.
Compare both tags in parallel per lookup and select a narrow data beat,
or pipeline the tag decision ahead of a single data read. Check the cost
of simultaneous lookup, fill and invalidate before assuming zero hit stalls.
Logical bits alone cannot predict RAM block packing or ALMs.

Before considering a second PP, measure how many lookups the four lanes can sustain.
Exercise dependent map-to-tile reads, conflicting addresses and refills concurrent
with hits. Compare a burst-capable explicit LOAD path and both 128-byte policies.
Record stalled cycles, DDR traffic, ALMs, M10Ks and
timing slack. The replay's byte-by-byte source history is an offline analysis aid.
Leave it out of RTL.

## Instructions for an RTL implementation

**Start from observable behaviour.** Use the C model for differential tests. A C helper,
loop, intermediate value or call boundary alone creates no requirement for a hardware block,
wire, register or single-cycle operation. Trace each proposed output to a consumer and a
specified observation. For each interface, document who drives it, when it is valid, which
edge accepts it, and what backpressure, reset and faults do to outstanding work.

### Frame timing decision for the next RTL design

[ADR 0038 §12](../adr/0038-graphics-v2-contract.md) separates simulation accounting
from [hardware completion](../../spec/devices/mmio-v14.md#frame-timing-profiles).
Use the existing COMPLETE state. IRQ 10 announces publication. Measure both transitions
independently using the [board comparison procedure](../fpga-and-verification.md#graphics-v2-frame-timing).
The current simulator and its timing tests stay unchanged.

| Observation | Simulator | RTL design |
| --- | --- | --- |
| COMMIT_COST, FRAME_COST, FRAME_REMAINING | Predicted edges and countdown | Read zero at the existing addresses. Preserve read-only access checks. Advertise that prediction is unavailable |
| Validation | Includes the predicted cost cap | Keep structural and access checks and bounded execution. Omit cost arithmetic and cost-only refusal |
| Completion | Start edge plus C | List has ended and all issued work, including final writes, has drained |
| Publication | First eligible vblank after completion, including the completion edge | Same publication rule driven by actual completion |
| Physical work exceeding prediction | No physical execution in the C model | No prediction-driven clock hold. Keep ordinary resource backpressure |

Zero means timing information is unavailable. Software waits on state, fences and publication
counters. Before shipping RTL, specify capability discovery, revise the kernel's
[64-vblank settle assumption](../../kernel/gfx_device.h), and define bounded fault recovery
without publishing partial output. Revisit the software cost limits used to split submissions.
Compare output and event order across profiles. Compare exact edges only where both profiles
promise them.

### Worked boundary between DMA and graphics

Consider a channel sending the last word of a band to a buffered memory controller.
The following are logical events. A local interface may already provide them.

| Event | Owner | Meaning to the consumer |
| --- | --- | --- |
| Transfer accepted | DMA and receiving port | Advance address and remaining count only on acceptance. Hold the request stable under backpressure |
| Last word accepted | DMA | No more words to issue for this transfer. Writes may still be outstanding |
| Writes drained | Memory interface | The required writes are visible to the next reader under the port's ordering rules |
| Frame complete | Graphics controller | List ended, PP and blitter finished, and all required writes drained successfully |
| Frame published | Frame sequencer | At an eligible vblank, latch the display state, advance publication and raise its interrupt |

Keep graphics publication, PCM FIFO policy and simulated time calculations outside a generic
DMA channel. Preserve the full 32-bit bus address and required access checks. See
[open issues (f) and (g)](../superpowers/plans/2026-12-10-graphics-v2-impl.md) for the proposed
sequencer split. Test with the last write accepted before vblank and drained after it.
The old front page must survive that vblank. A successful drain permits publication on the
next eligible one. A fault must not publish a partial frame.

### Implementation review

Before coding each block, draw its cycle schedule, assign a width to each datapath and identify
every simultaneous RAM access. Record an area estimate. Synthesize the smallest working path
first, then compare incremental cost by hierarchy as features are added. Include inferred RAM
ports, replicated logic and the timing critical path in the review.

| Preserve at the interface | Choices to explore in RTL |
| --- | --- |
| Start, completion, publication, interrupts and lock waits under the selected profile | A sequencer and bounded execution units. The C frame-start walk does not require a single-cycle frame |
| Accepted lists, refusal codes and indices for that profile, absence of partial effects on refusal | Reuse a decoder and arithmetic across validation and execution. Avoid expanding a bounded loop into thousands of copies |
| [Pixel ISA](../../spec/graphics/pixel-processor-v1.md) arithmetic, clipping, row overrides, masking, same-word results and DST | Derive required intermediate widths. Schedule synchronous RAM reads, forwarding, multiplies and writes within budget |
| Explicit scratch copies, coherent managed reads independent of hints, ordered output bytes, both band buffers and display pages | Infer banked RAM, test broadcast and port arbitration, and account for read-during-write behaviour |
| Frozen LIBGFX interface and LIBG2 fences | Exercise guest workloads and compare published pixels, fence order and exceptional cases |

For the first synthesis experiment, isolate one PP with its local memories. Include programs
with affine reads, a dependent register fetch, row overrides and masked writes. Check a complete
MiSTer build for ALMs, M10Ks, DSPs, clock slack, worst-case service time and memory contention.
Half of the ALMs already used is a planning assumption. Only a fit report establishes headroom.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
