<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# Inside the command processor

[Full-size block diagram](compact-cp.svg) · [Graphics subsystem](compact-graphics.md) ·
[Pixel processor](compact-pp.md) · [Command encoding](../../../spec/graphics/command-list-v1.md) ·
[Compact profile](../../../spec/devices/mister-compact-v2.md)

![Command slots, walker, decode paths, scoreboard, shared issue register and engine replies](compact-cp.svg)

MiSTer build 51 (`33b5caff`) has **one in-order command walker and two engines that
can work concurrently**. The walker can decode ENDB while the PP finishes a draw.
It can later issue groups for band B while the blitter exports band A. A blocked
command holds up every command behind it. The boxes show steps of a state machine,
each of which may take several 64 MHz clocks.

## From COMMIT to the first instruction

1. The CPU edits a working [slot](../../../fpga/graphic/compact/cp_store.sv).
   Each of two slots holds 1,024 list words and 256 descriptors of 16 words each.
   The walker addresses this 20 KiB store with a 13-bit word index.
2. COMMIT requests a metadata check. Once execution and slot copying are idle,
   [cons32_cp](../../../fpga/graphic/compact/cons32_cp.sv) uses the walker to check
   frame slot 0 and surface slots 1–31. The controller receives frame words, VRAM
   page ranges for upload locks and a verdict. Command checks happen during execution.
3. On permit, the CP switches to a validated slot or replays the active one. A switch
   starts copying inherited state into the new working slot, preserving guest edits.
   Once `issue_hold` clears, the walker reads the frame and sends 28 CONFIG writes.
   U18 and U21 start at `0x00010000` and the other uniforms at zero.

## How the walker decodes one command

The [walker](../../../fpga/graphic/compact/cp_walk.sv) runs
`FETCH → HEAD → [ARG1 → [ARG2]] → EXECUTE`. The 10-bit PC counts words.
The [decoder](../../../fpga/graphic/compact/cp_decode.svh) maps the high byte to
an exact argument count. HEAD checks the opcode, length byte, list bounds and
4,096-command budget. The low 16 bits carry the immediate. For a sequential command
the next PC is `PC + 1 + argument count`. Descriptor reads use `REQ → TAKE → NEXT_D`.

| Opcode in hex | Commands | What the [dispatcher](../../../fpga/graphic/compact/cp_dispatch.svh) does |
| --- | --- | --- |
| 00–06 | END, JUMP, CALL, RET, LOOP, ENDL, SKIPZ | Finish or select the next PC. Four return addresses and two nested loop counters are available. |
| 10–15 | SURF, PROG, UNI, UNIL, ROWTAB, RTAB | Bind surfaces, check FETCH/ALU pairs, load uniforms or set up row overrides and remap tables. |
| 20–23 | DRAW, DRAWD, BANDS, ENDB | Expand a box or sprite, open a band sequence or export a band. |
| 30–37 | LOAD, STORE, MOVE, COPY, KEY, FILL, EXPAND, LINE | Check and clip a [transfer](../../../fpga/graphic/compact/cp_transfer.sv). Compact V2 rejects explicit STORE with reason 7 before fetching its descriptor. ENDB generates the supported band store internally. |
| 40 | FENCE | Wait for all issued work to drain, then advance. |

UNI, UNIL, ROWTAB and BANDS take one argument. DRAW takes two. All other
recognized headers take zero. [Descriptor handling](../../../fpga/graphic/compact/cp_descriptors.svh)
records which texture, map and remap bindings the PP program requires.

## Where the scoreboard stalls issue

[cp_score](../../../fpga/graphic/compact/cp_score.sv) tracks five memory spaces by
bit number, from 0 to 4 — VRAM, input TRAM, map RAM, band A and band B. It compares
read and write masks. All live groups belong to the same draw because the next draw
waits at POS for the PP to become free. One pair of masks therefore covers all of them.

| Request | Conditions for issue, assuming no fault and space in the adapter |
| --- | --- |
| CONFIG | No outstanding GROUP or ROW. |
| ROW | PP free and the active blitter destination does not overlap the row source. |
| GROUP | Fewer than eight groups after any successful same-edge retirement and no ROW. The blitter cannot write a PP input or read or write the selected output band. The PP read mask includes input, map, the selected band and, when required, VRAM. |
| BLIT | No other blit outstanding. Its source must avoid PP writes. Its destination must avoid PP reads and writes. |

**Example — when can band B start?** The [band hazard fixture](../../../fpga/test/compact/band_hazard_test.sv)
holds the first ENDB completion back. Band A is being exported to VRAM offset zero
with a four-byte stride. The following cases show what can run before blitter DONE.

| Managed row table | Managed texture | Band B work allowed early |
| --- | --- | --- |
| `0x801000` | `0x800000` | ROW and then GROUP |
| `0x801000` | `0x000000` | ROW and its uniform update only. GROUP waits. |
| `0x000000` | `0x800000` | Neither. The walker waits at ROW_REQ before reaching GROUP. |

The [draw logic](../../../fpga/graphic/compact/cp_draw.svh) can prove that an ENDB
starting below 4 MiB with a stride below 4,096 bytes cannot reach inputs starting
at or above 8 MiB. This exception applies to an earlier export. The scoreboard
retains VRAM in the saved PP read mask so a later VRAM writer waits for live PP work.

## One issue register, two return paths

[vr_cp](../../../fpga/graphic/compact/vr_cp.sv) packs one valid bit, a two-bit
operation and a 42-bit payload. The PP and blitter see the same word. Only the
selected engine's READY can release it. A replacement can enter on the same edge.
A stalled word blocks both routes even if the other engine is ready.

| Op | Destination | Payload fields in bits, high to low | Completion |
| --- | --- | --- | --- |
| 0 CONFIG | [PP](../../../fpga/graphic/compact/vr_pp.sv) | Pad 1, address 9, data 32 | Accepted on READY. No DONE. |
| 1 GROUP | PP | Group X 8, row Y 12, coverage 4, band word 14, last PC 4 | Count at enqueue. Retire on PP DONE. |
| 2 ROW | PP | Pad 17, managed 1, address 24 | PP DONE returns 32 bits for a CONFIG update. The CP restores saved uniforms after the row. |
| 3 BLIT | [Blitter](../../../fpga/graphic/compact/vr_blitter.sv) | Pad 10, data 32, repeated six times | Track one transfer when word six enters the register. Retire on blitter DONE. |

The PP returns READY, DONE, FAULT and 32 data bits. The adapter remembers
`was_row` to route DONE. The blitter returns READY, DONE and FAULT independently.

### Registered PP receive port

The compact CP still drives 45 issue bits and receives 35 reply bits.
At 64 MHz the PP owns a head register and one spare. Both store the issue
word and eight private bits (span, DST, arithmetic, texture and folded PC).
These bits are computed on entry from PP configuration and the offered word.
Only the registered head can launch execution. READY is selected from
registered port state by the operation. There is no combinational path from
engine backpressure to the CP. Consumption can replace a head on the same
rising edge. A full receiver advertises credit on the edge after a pop.

GROUP and ROW transfer on VALID and READY. The scoreboard counts queued
work from CP enqueue through DONE. At the limit, a successful registered
DONE can release one credit on the same edge as a new group. A fault
blocks replacement. The eight-group limit includes both receive slots. CONFIG has no DONE. The CP holds it
until the PP has applied it and returned a registered acknowledgement.
An empty, free receiver captures the held write once, applies it on the
next eligible edge and acknowledges it in the following cycle. FENCE and
END cannot pass the held word. Palette CONFIG and BLIT retain their own
routes. A terminal fault discards queued younger words and blocks admission
until synchronous reset. Reset drops both words and any acknowledgement.

The internal receive port has 58 input bits (clock, reset, stop, config
window, consume, issue[45], decode[8]) and 54 output bits (credit,
head[45], decode[8]). No external PP width, board pin or bus operation changes.

The [bus suite](../../../fpga/test/compact/bus.sh) checks both directions
on flattened RTL and exercises [stalls and faults](../../../fpga/test/compact/pp_port_test.sv).
The [post-fit isolation audit](../../../fpga/mister/report-isolation.tcl)
also checks the CP and PP engine in both directions. On build 80, the
forward path reached indexed_data and the return path ran from the PP
front-end idle register to CP walker state.

In the eight-group [stream test](../../../fpga/test/compact/band_output_test.sv),
LDX and OUT draw 640 × 480 through the CP, PP, alternating bands and
stalled DDR model. The receiver sustained one group per clock inside
each of ten bands. The complete test including initialization took
128,212 clocks versus 128,188 with build 80 RTL. This is a simulation
result. Post-route margins still require a fit.

## Trace a 12-pixel draw

Use the list from `submit(12)` in the [engine fault fixture](../../../fpga/test/compact/engine_fault_test.sv)
and follow its issue path assuming successful replies. The fixture itself injects
failures and uses a stub PP. This example describes dispatch only.

| Word PC | List contents | Effect |
| --- | --- | --- |
| 0 | `11000020` | PROG selects descriptor 32 with final PP instruction 0. |
| 1–2 | `22010001 00000001` | BANDS selects target 1 with a band height of one row. |
| 3–5 | `20020000 00000000 0001000C` | DRAW at (0, 0), width 12, height 1. Emit group X values 0, 1 and 2 with mask `1111` into band A words 0, 1 and 2. |
| 6 | `23000000` | ENDB waits for the PP writes, then sends six BLIT words. |
| 7 | `00000000` | END waits for the transfer to finish. |

For this one-row export the six words are `00000019 00000000 00000000 00000000 00000000 0000000B`.
They encode the operation and source bank, source offset, VRAM destination, two
unused pitches and the two dimensions minus one. For a taller target the walker
switches banks and revisits the band body after enqueueing word six. A recognized
constant fill can instead encode a whole span in one zero-coverage GROUP.

## Completion and recovery

The walker considers work drained when the PP is free, no blit is live and the
issue register has space. The [held CONFIG test](../../../fpga/test/compact/pipeline_test.sv)
covers why that final condition matters. FENCE resumes at the next command.
END reports completion to [vr_control](../../../fpga/graphic/compact/vr_control.sv),
which acknowledges retirement separately from frame publication. IRQ 9 marks
start and IRQ 10 marks publication.

A malformed list reports its PC and reason and can be corrected and resubmitted.
A failed list cannot publish, although earlier VRAM writes can remain. A terminal
engine fault stops issue, waits for the scoreboard to go quiet, reports ENGINE
(reason 10) once and parks the walker in ABORTED until reset.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
