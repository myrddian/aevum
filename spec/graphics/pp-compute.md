<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Compact V2 pixel computation

This is the implementation contract for [ADR 0064](../../archive/adr/0064-four-lane-pp-compute.md).
It extends the [pixel instruction set](pixel-processor-v1.md) and [command list](command-list-v1.md).
Read the capability word at F005C370 before emitting extensions. Bit 0 advertises
extended programs and numerical bands. An absent register means unsupported.

## Program and group execution

PROG immediate bits 15..8 give the pair count minus one, 7..0 the first slot.
Check the entire range of 1 to 256 pairs in slots 32 through 255 before issue.
FETCH bits 10..5 carry the fourth bit of FETCH rd, ru, rv, ALU rd, ra and rb
respectively. Unused selectors and bits 4..0 are zero. The high bits of the ALU
selectors apply even to a NOP fetch. All 16 registers start at zero. Coordinate
reads precede FETCH writeback. The ALU reads the new sample and wins a write tie.

| ALU opcode | Meaning |
|---|---|
| 24 | REPEAT, low byte is count minus one |
| 25 | ENDREP, no operands |
| 26 | RESULT, ra as for OUT, unconditional |

Both controls require zero FETCH and zero unused bits. A group owns two frames
of body PC and remaining count. Branch from ENDREP before testing for end of
program, including PC 255. Preserve P and register state across back edges.
An empty body, third level, missing mate, bad selector or nonfinal RESULT
raises DESCRIPTOR on PROG. A numerical program cannot also use OUT or DST.
Replace N in the draw charge by the expanded length. Each loop costs
1 + count * (body + 1). With two levels and at most 256 pairs the length
fits 24 bits. Form the draw product in 64 bits. The model checks the expanded
work budget before executing a loop draw.

## Managed numerical input

Capability bit 4 enables TEX field 19..17. Zero retains legacy sampling.
Values 1, 2, 3 and 4 select signed byte, unsigned halfword, signed halfword
and word. Reject 5–7. Nonzero codes require a managed 8 bpp input at DRAW.
Apply LIN, AFF or REG to the first **byte**. For packed elements at column
i supply x = i times element size (REG), or scale the affine step. LIN is
a sliding window. Unaligned starts are legal. Normalise the first byte
as usual, then return zero for an incomplete element at the end of a row.
Never read padding. Assemble low byte first and sign extend signed values.
Word results are raw two's complement bits.

The experimental general sampler issues one four-lane request per byte.
Each goes through REQUEST, RESPONSE and SAMPLE, waiting for acceptance
and reply. Inactive requests skip the bus. Only the last SAMPLE writes
the register. A failed beat discards the partial value. ALU operand read
follows that write. Width does not change the number of logical pairs.
The C device charge estimates logical cost. Use RTL to time this serial path.

## Numerical bands

BANDS immediate bits 6..5 select indexed, numerical byte, halfword or word
respectively. Bits 4..0 select an 8 bpp VRAM descriptor with width in bytes.
A numerical target has role zero or raster back, a word-aligned base and
stride, and 1 to 1024 complete elements per row. Use the ordinary byte pitch
rounded to four in each 32 KiB bank. A numerical band takes any number of
DRAW commands at any position. Each is clipped to the target width in
elements and to the band rows. The program has one final RESULT. DRAWD is
refused. Each replay must draw at least once before ENDB. ENDB stores every
element of the band rows, and an element no DRAW covered stores whatever the
band buffer holds, so cover the target. Reject overlaps of a role-zero target
with sampled managed surfaces or a managed row table, including padding
between rows. Normal page exclusions apply. Write low bytes first and
preserve padding. After ENDB and FENCE, sample the result with an 8 bpp
managed view in byte coordinates. A word band on the raster back page draws
a true-colour raster when capability bit 5 is set (see below). Indexed and
true-colour raster pages flip. Other numerical targets do not.

## True-colour raster

Capability bit 5 advertises the true-colour raster of
[ADR 0071](../../archive/adr/0071-true-colour-desktop.md). RASTER bit 1 at
F005C010 selects it. A raster page then holds little-endian XRGB8888 words,
`0x00RRGGBB`, packed with a stride of four bytes per pixel: 2,560 bytes at
640 × 480 and 4,096 at 1024 × 768. Each
page reserves 3,145,728 bytes and starts on a 4 KiB boundary. Draw it with
word bands whose target has the raster back role and format 3, with byte
width four times the element width. Publication flips the raster pair as
for indexed pages. The scaler reads the front page from VRAM directly, so
the Copper, palette and raster regions do not apply. Writing RASTER while a
frame is in flight changes the page size used by that frame's checks; change
it only between frames.

## Compact hardware interface

The CP owns descriptor checks, loop validation and the group credit count.
The PP owns the code store, lane state and group retirement. All operations
use the graphics rising edge and synchronous reset. CONFIG drains earlier
groups. A stalled offer holds every bit until accepted. A fault suppresses
failed and younger writes. Return one group credit after the final band
reply or an ordered skip. ENDB keeps the existing six blitter words with
width and pitch expressed in bytes. No board pins are added.

The existing 45-bit issue bus has valid, a 2-bit operation and 42 payload bits.
For CONFIG the payload is zero, a 9-bit address and a 32-bit data word.
Address 28 loads final PC in 7..0 and restarts the program write cursor.
Addresses 32..63 stream ordered FETCH/ALU pairs, wrapping every 16 pairs and
incrementing the write page on address 63. Address 29 sets band format in 1..0.
Both cross vr_pp into cons32_pp on the existing 7-bit configuration address,
32-bit configuration data and write enable. GROUP retains the low four bits of
the final PC. High PC bits stay local. The CP supplies the first output word
of each group. For a halfword result the PP returns two consecutive masked
words. For a word result it returns four. Each uses the existing 32 data,
four mask, valid, ready and fault signals. On mask zero the adapter skips
the physical write. Keep every accepted beat in order and release credit after the last reply.
All other PP and CP pins and wrapper totals remain as in compact-ports.md.

## One-shot compute and readback

Capability bit 1 advertises one outstanding job and one download. The current
model reserves the working bank and serializes VRAM writers until release.
Submit with the renderer, commit queue and upload idle. Slot zero must
describe the current raster pair, valid without a flip. A mismatch fails
the job before it can write. The job uses
the working bank directly and never replaces the active frame, flips, replays,
or changes STARTED or PUBLISHED. It may issue state, control, numerical bands
and FENCE. Completion follows the last export and END. The final completed
target is the download source. GRAPHICS_RELEASE and explicit cancellation
discard the lease, including pending data. A fresh lease gets a new nonzero
generation. The graphics owner must release on handoff. A reset clears validity.

| Full-word MMIO | Read | Write |
|---|---|---|
| F005C370 | Capability bits | Reserved |
| F005C374 | Idle 0, running 1, complete 2, failed 3 | Submit 1 or release 0 |
| F005C378 | Job token | Reserved |
| F005C37C | Failure code and list index | First visible byte |
| F005C380 | Bytes remaining to pop | Visible byte count |
| F005C384 | Bytes remaining to produce | Start with completed token |
| F005C388 | Available words, 0 through 16 | Reserved |
| F005C38C | Pop little-endian word or Busy | Reserved |

The compact CSC routes this full-word range to graphics slot 0 for
both the CPU and list engines. The local word numbers are 20DC through
20E3 hexadecimal. F005C390 is outside the range. An address with a
different upper byte cannot alias the FIFO through this route.

A download skips stride padding and zero-fills a final partial word. The model
produces up to one word per tick, stopping before a full FIFO. Empty and stale
requests cannot expose prior data. Poll the available count before popping.

### Job port ownership

On the same graphics rising edge, vr_control registers one additional dispatch
bit, job, to vr_cp, cons32_cp and cp_walk. It selects the frozen working bank
during execution. Metadata validation still runs before permit. No bank swap,
frame interrupt or publication occurs. The 34-bit event bus carries the job
layout during execution only. Kind 1 carries byte base and kind 2 carries
stride or, with bit 31 set, visible height and row bytes. Hold the last layout
until END and the final export reply. Reset or failed retirement clears validity.

vr_control is the sole producer of the new 101-bit download demand
(valid, four enables and four 24-bit byte addresses) and consumes 35 reply
bits (ready, done, fault and 32 data). v2_review multiplexes these with the
PP demand only after job retirement, routing replies until the last accepted
request drains. The producer reserves FIFO space first. Stalled offers are
stable, cancellation discards replies and synchronous reset clears all tags.
The controller has one additional busy output for mux ownership. Total port
changes are +35 inputs and +103 outputs at the controller and +1 input at
each of the three CP boundaries. No new board or wrapper pins.

## VRAM lookups and colour

Capability bit 2 enables VTAB (opcode 16 hex) and VPAL (17 hex). Each takes
no argument words. Immediate bits 4..0 select a role-zero, word-aligned
8 bpp VRAM source. The first row must contain the entire load, disjoint
from valid raster pages. Other immediate bits are zero except as follows.

* VTAB bits 9..8 select T0 to T3. Load 256 bytes before any user issues.
* VPAL with bit 12 clear loads 256 little-endian RGB words. With bit 12
  set, bits 11..8 name a bank and only 16 words are read. Ignore each
  high byte. Only a frame can issue VPAL. Publish staged banks at its
  blank, even without a flip. Unchanged banks retain their live colours.
  Base writes return Busy during staging. Failure discards staged changes.
  Copper overrides still take priority and never edit the base.

Both operations drain before reading through the existing managed row port.
VTAB writes ordinary table configuration words. VPAL uses configuration
address 128 with entry in bits 31..24 and RGB in 23..0. The wrapper routes
this one-way write to the palette, with a 33-bit load input. The control
bus adds hold, publish and discard bits toward the palette and one busy bit
back. Hold prevents a successor from modifying a pending presentation.
The internal links are synchronous and reset drops all pending changes.
No external signals change.

## Group scheduling

The board build selects eight or twelve unretired groups including the issue
register. This changes no commands or guest-visible resource limits.
Managed TEX, local REMAP and numerical work share the four ALUs. The
sampler and instruction selector can advance different groups. Each group
holds two sample slots. In ADR 0064 the second can prefetch an independent
LIN or AFF one pair ahead. REG waits for the current PC in that design.
Each reservation is bound to one group, sample slot and eight-bit PC.
Hardware tags identify the slot and group. A reservation cannot be
reused until retirement. The simulator also checks the PC at issue.
The oldest ready group wins selection. At most one pair per group is in
execution. FETCH and ALU write independently with ALU precedence. Group
results leave in order and only the last band reply returns credit.

The FETCH and ALU memories each have 256 entries. The ALU store uses
seven spare bits of its 40-bit physical word to mirror register selectors.
Each lane uses a pair of 256 x 32 RAMs for two operand reads. Another pair
shared by all four lanes stores the four sampled bytes. All five pp_banks
instances use the graphics clock, two eight-bit read addresses, read
enable, an eight-bit write address, 32 data bits and write enable.
Two 32-bit outputs return on the following clock. Reset clears validity
outside RAM. No useful read depends on a same-address write collision.

The PP adds a 34-bit output for four byte indices and a table selector
and a 32-bit synchronous input from the existing four REMAP copies.
Read at X and consume on the following clock. Both sides are internal
to vr_pp. No external ports change.

### Experimental overlapping sampler (ADR 0067)

Release the front end at normalisation. Retain the request identity through
row multiplication and horizontal addition on the following two edges.
Block the next normalisation while the old sum is stalled. Look ahead up to
two pairs across a vacant FETCH, stopping at control. A REG read can pass
one pair only if neither coordinate can be written by it.
