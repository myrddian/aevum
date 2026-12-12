<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# LIBDRAW v1 · Indexed drawing on a CORE frame

**Guest ABI · 13 December 2026.** This specification uses the
[CORE recording contract](../../docs/superpowers/specs/2026-12-13-graphics-core-and-g2-design.md#specialist-recording-contract)
under [ADR 0040](../../docs/adr/0040-graphics-core-and-g2.md).
The existing [LIBG2 draw list](libg2-v1.md#the-draw-list) keeps its ABI.

LIBDRAW records 8-bit indexed drawing operations in application order.
A call names its frame, destination and complete drawing state. It has
no current pen, global clip, session or private command bank. LIBDRAW
can draw on a scene's output or process a text mask through CORE views
without linking either specialist.

## Interface

The `<cons32_draw.h>` includes `<cons32_gfxcore.h>`. Link LIBDRAW
with CORE. All calls return `Cons32DeviceStatus`. Rectangles and ink are
four-word values, passed by value. Coordinates and dimensions are pixels.

```c
Cons32DeviceStatus draw_fill(CoreFrame *frame, CoreView dst, CoreRect rect,
                             uint32_t color, uint32_t logic);
Cons32DeviceStatus draw_line(CoreFrame *frame, CoreView dst,
                             int32_t x0, int32_t y0, int32_t x1, int32_t y1,
                             uint32_t color, uint32_t logic);
Cons32DeviceStatus draw_copy(CoreFrame *frame, CoreView dst, int32_t x, int32_t y,
                             CoreView src, CoreRect rect, uint32_t logic);
Cons32DeviceStatus draw_key(CoreFrame *frame, CoreView dst, int32_t x, int32_t y,
                            CoreView src, CoreRect rect, uint32_t key, uint32_t logic);
Cons32DeviceStatus draw_expand(CoreFrame *frame, CoreView dst, int32_t x, int32_t y,
                               CoreView src, CoreRect rect, CoreInk ink);
```

`rect` identifies the destination for fill and the source for operations
with two views. For those operations, source pixel `(rect.x, rect.y)`
corresponds to `(x, y)` on the destination before clipping. A row advances
by its own view's byte stride. A source view and a destination view can
have different dimensions and strides.

| Operation | Source | Incoming byte | Skipped pixels |
| --- | --- | --- | --- |
| Fill | None | Constant colour | Outside the rectangle |
| Line | None | Constant colour | Outside the view or line |
| Copy | 8 bpp VRAM | Source byte | None within the joint clip |
| Key | 8 bpp VRAM | Source byte | Source equals key |
| Expand | 1 bpp VRAM | Foreground or background index | Clear bit with transparent background |

All destinations are writable 8 bpp VRAM views. Offscreen storage and
back roles are valid. A front role is permitted only as a transfer source.
Display roles resolve at frame start. The caller supplies compatible views
and the palette. These operations do not translate indices between palettes.

## Geometry and clipping

Use the destination view as the clip. For a narrower clip create a CORE
subview and express the original coordinates relative to its origin.
The clip is local to this call and cannot affect a later specialist.

- Origins and line endpoints are signed 16-bit values supplied as 32-bit
  arguments. Width and height must be in 0–65,535. Reject out-of-range
  values before narrowing. Negative extents are INVALID.
- Validate the frame, views, flags, colours and ranges even for an empty
  operation. A zero extent or empty intersection then succeeds with zero
  commands, no pinned views and no flip.
- For copy, key and expand, retain exactly the offsets `(u,v)` inside
  `[0,rect.w) × [0,rect.h)` for which both `(rect.x+u,rect.y+v)` and
  `(x+u,y+v)` lie in their respective views. Never restart the source
  at its original coordinate after clipping the destination.
- A line includes both endpoints. Follow the
  [integer line rule](../devices/mmio-v11.md#line) on the original segment
  and retain pixels inside the destination. Rounding clipped endpoints
  before stepping can change the pixels. Reversing endpoints preserves
  the set of pixels. A zero-length segment draws one pixel if visible.

For example, copying six pixels from source X = 3 to destination X = −2
in sufficiently wide views writes source columns 5 through 8 to destination
columns 0 through 3. The same rule applies to a mask at a non-byte origin.

## Pixel results

Colours and keys are 0–255. Use the [device logic modes](../devices/mmio-v11.md#logic-modes)
on each participating byte. With destination byte `d` and incoming byte `s`,
the four results are replace (0) `s`, XOR (1) `d ^ s`, AND (2) `d & s`
and OR (3) `d | s`. Other modes are INVALID. Apply the key or transparency
test before the logic operation. A skipped byte retains its previous value.

Expand reads the leftmost bit first. A source X coordinate selects byte
`x / 8` and bit `7 - (x % 8)` after clipping. The bit controls the incoming
colour using CORE's ink rules. For opaque ink, a zero bit participates in
the same logic operation as a one bit. Preserve padding bits and bytes
outside the view. No intermediate unpacked source is required.

## Aliasing and command order

Use the [V2 transfer rules](../graphics/command-list-v1.md#transfers).
For intersecting source and destination byte ranges of a copy or key,
equal strides use the device's overlap-safe order, including across
different views of one allocation. The result must match reading the
retained source before overwriting it. Intersecting retained ranges with
unequal strides are INVALID. Reject intersecting mask and destination
bytes for expand. Determine overlap after clipping, including the bytes
containing the first and last retained bits.

Record each nonempty operation as a single logical transfer. Declare all
sources read, the destination written and any destination read needed by
a logic mode. A keyed or transparent operation preserves previous writes
to skipped pixels. CORE enforces order for overlapping views, including
when a previous producer was a scene band store or a later consumer is a
LOAD. Do not reorder a fill past a text draw or a copy past its producer.

A valid operation has the pixel results of the corresponding V2 FILL,
LINE, COPY, KEY or EXPAND. Scaling, rotation, arbitrary PP programs and
font layout are outside this interface. Use explicit conversion and
CORE residency operations when crossing address spaces. Record transfers
before or after a [CORE band group](libgfxcore-pp-v1.md#recording-and-composition).
Close the group before copying or expanding over its result.

## Sharing a text mask

Given a borrowed [LIBTEXT mask](libtext-v1.md#mask-views), an equally
sized 8 bpp VRAM scratch view and an 8 bpp input TRAM view, this records
the preparation for a later PP draw. The caller retains both writable
views and handles submission. An empty run needs no conversion.

```c
Cons32DeviceStatus prepare_mask(CoreFrame *frame, CoreView mask, CoreRect area,
                                CoreView scratch, CoreView texture)
{
    CoreInk ink = {1, 0, 1, 0};
    Cons32DeviceStatus status;
    if (area.w == 0) {
        return CONS32_DEVICE_OK;
    }
    status = draw_expand(frame, scratch, 0, 0, mask, area, ink);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    return core_load(frame, texture, scratch);
}
```

If LOAD fails after expansion was recorded, discard the draft to abandon
both operations. The per-call guarantee does not roll back earlier calls.
With unchanged content and valid residency the caller may reuse the
texture directly on later frames.

## Errors and acceptance tests

INVALID covers malformed geometry, stale handles, invalid formats, role
violations, wrong context and forbidden overlap. NO_SPACE leaves the
draft exactly as it stood before the call. CORE owns device errors,
commit refusal, loss and publication. LIBDRAW has no state to restore.

- Exercise all four modes with old byte 0x5a and incoming 0x3c. Expect
  0x3c, 0x66, 0x18 and 0x7e respectively. A matching key leaves 0x5a.
- Expand mask byte 0x81 with ink indices 9 and 2. Expect 9 on pixels
  0 and 7, and 2 elsewhere when opaque. Repeat with transparent ink,
  negative destination X, a non-byte source X and padded rows.
- Copy in both directions across aliased subviews. Verify unchanged
  padding, rejection of unequal overlapping strides, successful disjoint
  copies and no allocation or flip for fully clipped draws.
- Check all line octants, ties, reversed endpoints, single points and a
  clip that removes the first pixel. Compare with the device reference.
- Follow a scene with a filled panel and text, then reverse the ordering.
  Verify both images, single submission and that an exhausted list never
  turns a partial panel into a separate frame.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
