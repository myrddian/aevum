<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# LIBGFXCORE v1 · Programmable pixel draws

**Guest ABI · 13 December 2026.** This extends the
[CORE recording contract](../../docs/superpowers/specs/2026-12-13-graphics-core-and-g2-design.md#specialist-recording-contract)
under [ADR 0040](../../docs/adr/0040-graphics-core-and-g2.md).
A game can run its own [PP v1 program](../graphics/pixel-processor-v1.md)
in the same frame as a scene, a transfer or text. The command processor
(CP) selects state and dispatches draws. The pixel processor (PP) executes
the program on groups of four pixels. CORE owns the CP list and submission.

## Interface

These declarations belong in `<cons32_gfxcore.h>`. The program input is
ordinary guest memory. [LIBPP](libpp-v1.md), an offline tool and a constant
array all produce the same format. CORE links independently of LIBPP.

```c
typedef uint32_t CoreProgram;
typedef uint32_t CoreBinding;

#define CORE_PP_V1 1u

Cons32DeviceStatus core_program(CoreContext ctx, uint32_t isa,
                                const uint32_t *words, uint32_t pairs,
                                CoreProgram *out);
Cons32DeviceStatus core_drop_program(CoreContext ctx, CoreProgram program);
Cons32DeviceStatus core_bind(CoreContext ctx, CoreProgram program, CoreBinding *out);
Cons32DeviceStatus core_drop_binding(CoreContext ctx, CoreBinding binding);
Cons32DeviceStatus core_bind_surface(CoreContext ctx, CoreBinding binding,
                                     uint32_t s, CoreView view);
Cons32DeviceStatus core_bind_uniform(CoreContext ctx, CoreBinding binding,
                                     uint32_t u, uint32_t value);
Cons32DeviceStatus core_bind_remap(CoreContext ctx, CoreBinding binding,
                                   uint32_t t, const uint8_t *indices);
Cons32DeviceStatus core_bind_rows(CoreContext ctx, CoreBinding binding,
                                  CoreView rows, uint32_t first, uint32_t count);
Cons32DeviceStatus core_begin_bands(CoreFrame *frame, CoreView target,
                                    uint32_t backdrop);
Cons32DeviceStatus core_draw(CoreFrame *frame, CoreBinding binding, CoreRect area);
Cons32DeviceStatus core_end_bands(CoreFrame *frame);
```

## Programs and bindings

1. At setup, pass `CORE_PP_V1` and 1–256 pairs. Pair i is FETCH at
   `words[2*i]` followed by ALU at `words[2*i+1]`. No slot headers or
   padding. Copy exactly those words. Reject an unsupported ISA and apply
   the [PROG checks](../graphics/pixel-processor-v1.md#validation) before
   creating an immutable program. Record the surface and remap requirements,
   explicit and implicit uniform reads, DST use, pair count and maximum
   fetch charge. Reject contradictory uses such as one S for map and texels.
2. Create one or more independent bindings of the program. Each starts
   with no surfaces or remaps, row overrides disabled and U0–U27 zero
   except U18 and U21 set to 65536. Changing one binding leaves the others
   untouched. Binding a program reserves no physical PP or descriptor slot.
3. Set inputs by logical index. Check each update before replacing its
   previous value. Record explicit assignments even when equal to a default
   so a [scene override](libscene-v2.md#custom-pixel-programs) can detect
   conflicts. Unassigned uniforms use the defaults. Missing required views
   or remaps make a draw INVALID. A binding can be assembled in any order.

| Call suffix | Contract |
| --- | --- |
| `surface` | S0–S7. TEX needs a 4 or 8 bpp input TRAM view. TILE and SPR need 4 bpp input TRAM. TILE's map needs map RAM. Enforce every use of a shared S. Preserve the sampling view's wrap flag. |
| `uniform` | U0–U27, one unchanged 32-bit pattern. Follow [sampling parameters](../graphics/pixel-processor-v1.md#sampling-parameters) for packed scroll, layer, matrix, reference and sprite words. |
| `remap` | T0–T3. Copy exactly 256 palette indices in byte order. The caller may reuse the array on return. |
| `rows` | One input TRAM view. Override 1–8 consecutive uniforms starting at `first`, ending at or before U27. Require at least `4 * count` bytes per row. Pass three zeros to disable. |

Row y is indexed by target-local y, including on later bands. Load its
little-endian words for that row only. Rows beyond the table height use
the binding's ordinary values. CORE can temporarily use an S to latch
ROWTAB before installing the draw's S values. No texture binding is
permanently reserved for this purpose.

## Recording and composition

Begin a band group on a writable 8 bpp VRAM view, 1–1,024 pixels wide
and 1–4,096 high, within device limits. A backdrop index of 0–255 defines
every pixel of that view, even for an empty group. Pixels outside the view
are preserved. CORE may elide the backdrop only if it proves full coverage
before any destination read. A [scene](libscene-v2.md#custom-pixel-programs)
can also open a group with its world already recorded.

Draw rectangles use the target's coordinates, including LDX, LDY and the
origin for sampling. Clip to the view and each band. Negative extents are
INVALID. An empty or fully clipped rectangle contributes nothing. A clipped
draw never restarts a texture at its left edge. Execute draws in call order.
DST reads the lane's byte as it stood at the start of this draw, including
earlier draws in the band. A predicated-out write leaves the preceding
result intact. **Starting a new group replaces the target.**
To sample previous VRAM contents, explicitly LOAD them into a compatible
input view before opening the group.

Only draws and end are allowed as contributions inside a group. Reject
nesting, unmatched end, draw outside a group, transfers inside it and submit
with an open group as INVALID. Discard is always available. Begin reserves
space for the entire backdrop and closing stores. Each append reserves its
extra cost atomically. End closes the group for later work in the same draft.
It neither submits nor waits. CORE orders stores before overlapping consumers.

### Numerical results and VRAM tables

The [compact PP](../graphics/pp-compute.md) shares the ordinary program,
binding, resource and draft APIs. The driver checks capabilities before using
extended commands. Unsupported devices return FAULT_UNAVAILABLE.

```c
#define CORE_PALETTE_ALL 16u
Cons32DeviceStatus core_bind_table(CoreContext ctx, CoreBinding binding, uint32_t t, CoreView source);
Cons32DeviceStatus core_palette_load(CoreFrame *frame, CoreView source, uint32_t bank);
Cons32DeviceStatus core_compute(CoreFrame *frame, CoreView target, CoreBinding id, uint32_t bits);
Cons32DeviceStatus core_readback(CoreFrame *frame, uint32_t first, uint32_t bytes, void *out);
```

Use word-aligned, role-zero, 8 bpp VRAM views. The first row of a table
contains 256 byte values. CORE counts 256 bytes of VRAM traffic for each
band that loads the table. A palette holds 256 RGB words for `CORE_PALETTE_ALL`
or 16 words for a bank from 0 to 15. A palette change belongs to a frame.
Submit it with `core_submit`, with or without a raster flip. Reuse the uploaded
views across presentations. [PPCHECK fields](../../tests/graphics/fields.c)
keeps two palettes and two curves resident. Each accent view covers 64
bytes of the palette. Wait for CORE_PUBLISHED before reusing its storage.

The [typed TEX operations](../graphics/pp-compute.md#managed-numerical-input)
require compact PP_CAPS bit 4 and a managed CORE_INPUT view at 8 bpp.
`core_program` checks support and tracks that requirement even if the
same slot also supplies ordinary TEX. A typed TEX and TILE cannot share
one input binding. For older targets construct a byte-only program with
`pp_load_le` and sign extend as needed. The native and fallback paths
are illustrated by [GRAVITAS](../../examples/graphics/gravitas/kernels.c).

`core_compute` records a full dispatch, ENDB and FENCE. Pass 8, 16 or 32.
Width and stride are bytes. A width of 10 and stride of 12 holds five
16-bit values per row with two padding bytes. A managed input or row table
must be disjoint from the target, including padding between rows. Views
may share one allocation. Rebind the target as managed input for the next
pass. CORE replaces stale surface bindings when a later pass writes back
to an earlier input.

`core_readback` accepts only numerical passes, including those captured
in prepared lists. Mixing in a frame command such as a palette load returns
INVALID before upload and leaves the draft available for `core_submit`.
Readback runs once without a flip or a frame fence. It copies a nonempty
byte range from the final result to guest RAM
and releases the device reservation. Offset and length count visible bytes
only. Neither needs alignment. Success consumes the draft. BUSY leaves it
available for retry. Discard the output on any error. Use `core_submit`
instead when all results stay in VRAM. The [guest test](../../tests/graphics/compute.c)
covers reuse of one allocation, a 256-pair program and a prepared list.

### Asynchronous numerical jobs

~~~c
typedef uint32_t CoreJob;
Cons32DeviceStatus core_job_start(CoreFrame *frame, CoreJob *job);
Cons32DeviceStatus core_job_poll(CoreContext ctx, CoreJob job);
Cons32DeviceStatus core_job_finish(CoreContext ctx, CoreJob job, uint32_t first,
                                   uint32_t bytes, void *out);
Cons32DeviceStatus core_job_dma(CoreContext ctx, CoreJob job, uint32_t first,
                                uint32_t bytes, void *out, uint32_t bank);
~~~

Start accepts the same nonempty numerical draft as core_readback. It
performs any pending uploads, installs the working list and starts the
device. Success consumes the public frame handle and returns immediately
after launch. BUSY before launch leaves the draft available for retry.
The owner can do independent CPU work. One job holds the context's draft
and pins its resources until completion. A new draft, a second submission
or an upload must wait. Stale copies of the submitted frame cannot
change the frozen draft.

Poll once for PENDING or OK. OK leaves the completed result reserved.
Finish waits if necessary, copies the requested bytes using the CPU and
releases the job. Pass offset zero, size zero and NULL to release without
downloading. Use core_submit to combine compute with display work.
A refused or lost job is terminal. After a screen handover follow the
usual context recovery procedure. Invalid range arguments leave the
job intact. A stale job handle is invalid.

On compact PP64, core_job_dma is an alternative blocking finish. The
caller reserves compact list bank 0 or 1 exclusively for this call. The
driver programs its configuration and acknowledges its terminal events.
Use a word-aligned RAM destination outside data-stack homes and a nonzero
multiple of four bytes. The first visible byte can be unaligned. The
driver skips row padding. A valid DMA finish consumes the job, including
on BUSY from an occupied bank or IO from a failed transfer. Discard all
partial data on failure. INVALID and FAULT_UNAVAILABLE before transfer
allow retry using the CPU path. The default core_readback never takes a
DMA bank.

Capability bit 3 of PP_CAPS selects fixed-source COPY on either compact bank.
The driver waits for up to 16 available words, issues one descriptor for that
burst and waits for its terminal event under the graphics guard. Earlier
hardware receives one descriptor per word. The public call is still blocking.

An accepted job retains the list and descriptor words known to occupy
the working bank, including data slots beyond a short job's prefix.
The driver still withdraws surplus surface bindings. Sprite and compiled
list shortcuts do not survive a job. A failed bank write, a rejected job
or a lost context invalidates the shadow. Use core_status after start
to inspect this submission's write counts. See the
[guest checks](../../tests/graphics/io.c) and the
[PP64 measurements](../../docs/research/machine-review/pp-io.md).

### Capture and reuse

A draw captures its binding revision. Subsequent uniform edits affect later
draws only, including in the same draft. Retain immutable revisions and pin
referenced storage under the shared recording contract. Read resident bytes
in frame order, including a LOAD earlier in this draft. Rebinding a view
cannot redirect a recorded draw. A failed update or draw changes nothing.
Use INVALID for bad handles, formats, operands or state and NO_SPACE for
exhausted pools or frame budgets. Leave outputs untouched on failure.

Dropping a program returns BUSY while a binding references it. Dropping a
binding returns BUSY while installed on a scene. Recorded revisions retain
their own references independently of dropped handles. Releasing a borrowed
view invalidates its use in future draws. On LOST keep CPU program words,
invalidate bindings and installed state, and check ISA support again on
restore. Recreate bindings with current views. BUSY or refusal at submit
keeps the draft and its captured values for retry or discard.

### Emission and cost

- Allocate one consecutive extent of one to 32 slots per program, rounding
  up to eight pairs per slot. A descriptor remap needs four consecutive
  slots. A VRAM table uses a surface slot. Share identical immutable data. Budget after driver reservations.
- Lower the group to [BANDS and ENDB](../graphics/command-list-v1.md#band-replay).
  Establish every required value on every replay, including disabled ROWTAB
  and uniforms overwritten by DRAWD. Omit a write only if the incoming
  state is known on every path, including the first and subsequent bands.
- Cache code validation and command layout. A uniform-only edit patches the
  changed data when layout is stable. Preserve distinct values for two draws
  with different captures. Never reassemble unchanged programs on submit.
- Charge [each dispatch](../graphics/command-list-v1.md#dispatch) per band.
  For N expanded pairs the group charge is N PP cycles, doubled if any fetch uses AFF
  or REG. Include state, clipped draws, backdrop, replay and stores in CORE's
  frame estimate. A future driver may schedule independent work differently
  while preserving pixel order, dependencies and the public fence contract.

## Acceptance tests

- Compare a constant array and a LIBPP program against the same raw G2 list.
  Test counts 0, 1, 8, 9, 16, 17 and 256, bad fields, an unsupported ISA and
  fragmentation leaving two free slots that are not consecutive.
- Check wrong-space and stale inputs, a missing T, rows ending at U27 and
  U28, a short row and a short table. Replay with eight textures. Follow
  a row override and a sprite draw with an ordinary draw using defaults.
- Draw twice with different U0 and T0 values on one binding. Verify both
  results after rebinding, discard, refusal and retry. Check pins through
  publication and restore after loss.
- Poison both output buffers. Verify a keyed overlay with DST over a scene
  across three bands, an empty group, a clipped subview and a later COPY.
  Reject a nested begin, submit before end and exhaustion halfway through
  recording without corrupting previous contributions.

### Reference pixels for a shared band

Use a 16 × 8 target, band height 3 and output buffers filled with 0xee.
Start each band with backdrop 7. Draw the [keyed texture](libpp-v1.md#keyed-texture)
over the whole view. Its byte at linear index i is 11 when i is divisible
by three and zero otherwise. Then draw the [remapped sprite](libscene-v2.md#custom-pixel-programs)
at (4, 0) with one 8 × 8 tile of packed bytes 0x10, bank zero, no flips
and T0 entries 0 and 1 set to 77 and 91 respectively.

For each pixel, x is i modulo 16. Expect 91 at columns 5, 7, 9 and 11.
Elsewhere expect 11 where i is divisible by three and 7 otherwise. Check
all 128 bytes, including the last two rows that reuse the first buffer.
Neither 77 nor 0xee should appear. This vector exercises the switch of
S0 from an 8 bpp texture to a 4 bpp atlas and back on replay.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
