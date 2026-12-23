<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# LIBGFXCORE v1 · Managed V2 graphics

**Guest ABI · 13 December 2026.** [aevum_gfxcore.h](../../compiler/runtime/include/aevum_gfxcore.h)
defines the types and signatures. [ADR 0040](../../archive/adr/0040-graphics-core-and-g2.md)
assigns ownership of a managed session to CORE. The [recording contract](../../archive/designs/2026-12-13-graphics-core-and-g2-design.md#specialist-recording-contract)
defines shared coordinates, status conventions, ordering and lifetime.
[Programmable draws](libgfxcore-pp-v1.md) are part of this ABI.

## Linking

Compile guest C for ISA v6. The V2 system image provides these objects in
`/SYS/LIB` and headers in `/SYS/INCLUDE`. Link one instance of each required
object with the application and the normal C runtime.

| Object | Header | Depends on |
| --- | --- | --- |
| LIBGFXCORE.O | aevum_gfxcore.h | [LIBG2DRV.O](libg2-driver-v1.md) |
| LIBSCENE2.O | [aevum_scene2.h](libscene-v2.md) | LIBGFXCORE.O |
| LIBDRAW.O | [aevum_draw.h](libdraw-v1.md) | LIBGFXCORE.O |
| LIBTEXT.O | [aevum_text.h](libtext-v1.md) | LIBGFXCORE.O |
| LIBMATH.O | [aevum_math.h](libmath-v1.md) | Runtime only for CPU lookup. PP helpers use LIBPP.O and LIBGFXCORE.O. |
| LIBPP.O | [aevum_pp.h](libpp-v1.md) | None beyond the runtime |

The `gc_` symbols are private between matching builds of the libraries.
Use the `core_` calls from applications. The standalone [LIBSCENE.O](libscene-v1.md)
continues to use [LIBG2.O](libg2-v1.md). A program links only one G2
implementation. An application taking direct driver ownership is responsible
for the complete working set. Never mix direct writes into a CORE session.

## Context and views

- `core_open(mode, flags, &ctx)` acquires one task-owned V2 session. Pass
  `CORE_640` with zero, `CORE_TEXT_OVERLAY` or `CORE_HIDDEN`, or
  `CORE_1024` with zero. [Managed session rules](libg2-driver-v1.md#ownership) apply. After
  `core_close`, the same task can start a fresh context in the same mode.
  All previous handles remain invalid. A V1
  device returns FAULT_UNAVAILABLE. Use `core_caps` to query the dimensions,
  graphics epoch, VRAM and TRAM byte counts. `core_palette` writes RGB
  entries for raster (0) or scene (1). Palette changes are immediate.
- `core_alloc` reserves bytes in CORE_VRAM, CORE_INPUT or CORE_MAP. Use
  zero flags or CORE_PAGE for a VRAM allocation on disjoint upload pages.
  Input and map allocations use aligned first fit. Retain the CoreResource
  for upload and release. `core_upload` writes VRAM immediately. The offset
  and byte count must be multiples of four. An optional progress pointer
  receives the number of bytes sent, including partial progress on a
  driver interruption. An invalid range sends no bytes.
- `core_fits` tells whether `core_alloc` would find `bytes` of VRAM, with zero
  flags, once the `count` VRAM allocations in `freed` were released: OK or
  NO_SPACE. It counts entries as well as bytes, and searches the heap as an
  allocation does, so a caller can choose what to release before releasing any.
  It changes nothing, and does not say whether an allocation is still in use. A
  handle that is dead, repeated or not in VRAM is INVALID.
- `core_view` borrows storage. Supply an offset and stride in bytes, pixel
  dimensions from 1 to 4,096, bpp of 1, 4 or 8, matching space and role zero.
  With CORE_MANAGED (4), use a VRAM allocation and set the view space to
  CORE_INPUT or CORE_MAP. This binds the backing allocation for PP reads.
  CORE_WRAP enables texture wrapping and CORE_READ_ONLY forbids destination
  use. A view must fit through its last row. `core_view_info` returns its
  description. `core_subview` inherits stride, role and flags and requires
  a byte-aligned origin. Drop child views before dropping the parent.
- `core_backbuffer` creates a display view. The four roles are
  CORE_RASTER_BACK, CORE_SCENE_BACK, CORE_RASTER_FRONT and CORE_SCENE_FRONT.
  Front views are read-only. A raster follows the selected mode. A scene
  page uses a 640-byte stride and 480 rows. Display roles resolve at frame
  start. A write requests the corresponding flip at publication.
- `core_release` retires an allocation and all its views. A live draft
  reference or outstanding use returns BUSY. A dropped or recycled handle
  cannot be used to bind new work. `core_close` retires the session and
  invalidates its handles. Close the font and detach the scene explicitly
  to release their storage earlier.

## A frame

Open one draft with `core_begin`. Record operations in application order.
A rejected contribution leaves earlier operations intact. `core_load`
copies VRAM to explicit input or map RAM. For a managed destination it
records an advisory prefetch. `core_store` copies explicit scratch in the
reverse direction and rejects managed sources. CoreStatus.cost reports
validation cost. FRAME_COST includes charged cache fills once effects run.
Both require equal heights and equal row byte counts and preserve the
two pitches. Neither call translates pixels. Record transfers outside
[band groups](libgfxcore-pp-v1.md#recording-and-composition).

On [V2](../devices/mister-compact-v2.md#graphics-submission-and-errors),
a valid `core_store` call returns `AEVUM_DEVICE_FAULT_UNAVAILABLE` without
changing the draft, reserving descriptors or charging the frame. Invalid arguments
still return INVALID. Keep data needed for later reuse in VRAM or main memory.
`core_load` and the automatic output transfer at `core_end_bands` remain available.
The obsolete `emulator_2` profile (once called full V2) retains explicit scratch readback.

The following guest code draws a solid rectangle over an existing scene.
The caller owns the context, the back view, the scene and presentation
timing. A failed submit can also be retried while the draft remains open.

```c
#include <aevum_draw.h>
#include <aevum_scene2.h>

AevumDeviceStatus present(CoreContext ctx, SceneId world, CoreView screen,
                           CoreFence *out)
{
    CoreFrame frame;
    CoreRect panel = {8, 8, 128, 24};
    AevumDeviceStatus status = core_begin(ctx, &frame);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    status = scene_render(&frame, screen, world);
    if (status == AEVUM_DEVICE_OK) {
        status = draw_fill(&frame, screen, panel, 3, 0);
    }
    if (status == AEVUM_DEVICE_OK) {
        status = core_submit(&frame, out);
    }
    if (status != AEVUM_DEVICE_OK && status != AEVUM_DEVICE_LOST) {
        core_discard(&frame);
    }
    return status;
}
```

`core_measure` inspects a complete draft without touching the device.
CoreMeasure counts list words including END, surface and data slots,
decoded commands with replay, VRAM traffic, pending CPU upload bytes
and predicted device edges. The estimate includes the frame latency
allowance and band stores. Guest preparation, upload time, commit
settlement and blank waits are separate costs.

`core_submit` emits changed words and commits once. A successful submission
returns a CoreFence. `core_status` reports actual list and descriptor words
written, uploaded bytes, the recorded device cost and any refusal code and
index. The budget fields identify the last failed reservation, its requested
amount and available capacity. `core_discard` releases draft pins and keeps
CPU edits. Only acceptance advances the installed state of a scene or font.

Use `core_wait` with CORE_STARTED to reuse the working bank and
CORE_PUBLISHED to observe completed writes and flips. A timeout of zero
polls. The value 0xffffffff waits indefinitely. Other values are in
milliseconds. CONFLICT suspends device access. LOST cancels a draft and
expires its views, bindings, installed data and fences. After `core_restore`,
recreate views of retained allocations, re-upload assets, reload resident
data and rebind programs and scenes. CPU program words, scene edits and
text content survive. Text rebuilds its views and atlas on demand.

## Hardware glyph plane

In `CORE_1024` the single-buffered glyph plane sits above the raster.
These operations take effect immediately, independent of any frame draft.
They return INVALID in `CORE_640`. For text drawn into a surface use
[LIBTEXT](libtext-v1.md).

- `core_glyphs(ctx, &cfg)` sets the plane enable (0 or 1), cell size
  (`CORE_GLYPH_8X16`, `CORE_GLYPH_8X8` or `CORE_GLYPH_16X16`), font
  (0–4095) and signed 16-bit pixel origin.
- `core_glyph_rows(ctx, x, y, cells, stride, count, rows)` writes packed
  glyph words from word-aligned RAM. Stride counts words and must be
  between count and 65,536 inclusive. A single row uses stride equal to count.
- `core_glyph_move(ctx, dx, dy, sx, sy, w, h)` copies a rectangle in
  the glyph map. Vertical overlap scrolls safely in either direction.
  On the same row, source and destination must coincide or be disjoint.
- `core_glyph_fill(ctx, bounds, cell, edge)` fills a `CoreRect` measured
  in glyph cells. The first and last columns receive the packed word
  `edge`, including the single-column case. Interior columns receive
  `cell`. Pass the same word twice for a uniform fill.
- `core_glyph_load(ctx, first, bits, bytes)` uploads bytes into the 32 KiB
  glyph RAM. The offset is first times the current glyph size in bytes,
  initially 16. The start and the whole transfer must fit.

All map rectangles must fit the 128 × 96 cell map, with origins inside
it. Empty rectangles transfer nothing. A handover may interrupt a transfer
after a prefix. Refresh the map and custom glyph data after restoring the
context. See the [driver transfer rules](libg2-driver-v1.md#glyph-transfers).

## Display Copper

Use `core_copper_commit(ctx, moves, count)` to select a complete list of
`AEVUM_COPPER_MOVE(line, target)` and value pairs. Count moves, up to
1,023 in ascending scanline order with ties allowed and at most eight per
line. Use `core_copper_disable(ctx)` to restore baseline display settings.
Both calls are synchronous and independent of the draft and compiled lists.
They check ownership and wait for the display latch using the
[G2 display rules](libg2-v1.md#palette-and-display). Install a repeating
list once and submit it again after restoring a lost session. A discard
does not undo display changes. For per-row PP uniforms use `core_bind_rows`.

## Optional compiled lists

A `CoreList` is an opaque, context-local handle. Compile the invariant
prefix once. CORE keeps the encoded commands, descriptors, surface
generations and fixed costs. A list holds no device session of its own.

| Call | Effect |
| --- | --- |
| `core_compile(&frame, &list)` | Snapshot a draft outside a band group. The draft stays open. It can be submitted, extended or discarded. Compilation writes no device state. |
| `core_begin_list(ctx, list, &frame)` | Begin with this prefix already recorded. Zero gives the same empty draft as `core_begin`. Append normal operations, measure, discard or submit in the usual way. |
| `core_submit_list(ctx, list, &fence)` | Submit a nonzero list as the entire frame. This includes current scene edits. A failure leaves no new open draft and leaves the output fence unchanged. |
| `core_drop_list(ctx, list)` | Release the CPU snapshot. An open replay of the list returns BUSY. Submitted resources retain their normal fence protection. |

For example, prepare a built-in scene after loading the atlas and maps.

```c
AevumDeviceStatus prepare_world(CoreContext ctx, SceneId world, CoreView screen,
                                 CoreList *list)
{
    CoreFrame frame;
    AevumDeviceStatus status = core_begin(ctx, &frame);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    status = scene_render(&frame, screen, world);
    if (status == AEVUM_DEVICE_OK) {
        status = core_compile(&frame, list);
    }
    core_discard(&frame);
    return status;
}
```

After `scene_set_positions` or `scene_set_scroll`, use
`core_submit_list(ctx, list, &fence)`. To add a changing HUD, use
`core_begin_list(ctx, list, &frame)`, append the HUD and call
`core_submit(&frame, &fence)`. Each replay begins at the original prefix.
Appended work lasts for one frame. A direct submission during a draft
returns BUSY. Check the returned status and wait on successful fences
as for `core_submit`.

Compile closed PP groups, transfers and drawing commands by value. Changing
a PP binding later leaves the captured words intact. Source pixels are
read at execution time. A prefix may include one [built-in scene](libscene-v2.md#compiled-replay).
Drafts with deferred uploads, borrowed masks, text completion callbacks,
multiple scene contributions, open-ended scene groups, scene overrides or
another compiled prefix return INVALID from `core_compile`. These operations
can still follow the prefix in a normal draft. The caller retains the
original draft on compilation failure.

Up to four lists can coexist. A fifth returns NO_SPACE. Lists borrow their
views between replays. Dropping a referenced view, releasing its allocation
or invalidating the scene layout makes that list unusable. Replay validates
the generations before any device writes and returns INVALID for a stale
handle. Drop the stale list and compile the new layout. LOST and close
free all lists. The driver still checks ownership and epoch on every write.
Switching lists, appending commands or recovering after a failed bank write
uses the normal comparison or installation path. Consecutive submissions
of the same installed list can skip the static bank comparison.
The compiled prefix retains the fixed device cost, including rounded
VRAM traffic. Direct replay adds the current sprite charge and checks the
frame limit before writing. The backend passes the last patch batch and
commit together to [G2](libg2-driver-v1.md#caller-contract). Failure
invalidates the installed image and preserves the edits for a retry.

## Limits and verification

The current context has 64 allocation entries, 128 views including borrowed
masks, 32 programs, 32 editable bindings and 16 captured scene overrides.
VRAM assets also consume G2's 64 asset entries. Each font needs two.
A draft has 256 completion registrations and 256 deferred upload ranges.
The driver reserves slot 255. The other limits follow the
[command-list ISA](../graphics/command-list-v1.md), including 31 surface
slots, 223 usable data slots, 1,024 list words, 4,096 decoded commands
and 16 million device edges. Exhaustion returns NO_SPACE. CORE never
silently drops a sprite or commits part of a draft.

Run `make test-gfxcore` to boot the [mixed guest](../../tests/graphics/mixed.c)
at both resolutions, verify installed objects, compare pixels and check
the cost estimate against the device. The [lending test](../../tests/graphics/epoch.c)
also exercises conflict, loss and restore. Use `make test-libpp`,
`make test-libdraw` and `make test-scene2` for focused comparisons.
`make bench-scene2` times 120 frames per motion level for raw, standalone
bulk, ordinary CORE and direct list submission. `make profile-scene2`
breaks down guest time across the managed and standalone paths.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
