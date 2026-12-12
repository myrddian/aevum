<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# LIBTEXT v1 · Text runs and shared glyph masks

**Guest ABI · 13 December 2026.** This specification uses the
[CORE recording contract](../../docs/superpowers/specs/2026-12-13-graphics-core-and-g2-design.md#specialist-recording-contract)
under [ADR 0040](../../docs/adr/0040-graphics-core-and-g2.md).
The [existing LIBG2 text commands](libg2-v1.md#text-commands) keep their ABI.

LIBTEXT turns a sequence of glyph indices into one reusable monochrome
image. The same run can supply a scoreboard label, a mask for LIBDRAW
and a texture source for a custom renderer. Layout and caching belong
to LIBTEXT. Allocation, upload ordering, page locks and submission belong
to CORE. LIBTEXT depends on CORE alone.

## Interface

The `<cons32_text.h>` includes `<cons32_gfxcore.h>`. Link LIBTEXT
with CORE. TextFont and TextRun are nonzero, generation-checked handles.
A TextMask occupies six words. It is a borrowed result for one draft.

```c
typedef uint32_t TextFont;
typedef uint32_t TextRun;

typedef struct {
    CoreView view;
    CoreRect area;
    uint32_t revision;
} TextMask;

Cons32DeviceStatus text_open(CoreContext ctx, const uint8_t *rows,
                             uint32_t lines, TextFont *out);
Cons32DeviceStatus text_reload(TextFont font, const uint8_t *rows);
Cons32DeviceStatus text_reserve(TextFont font, uint32_t capacity, TextRun *out);
Cons32DeviceStatus text_set(TextRun run, const uint8_t *glyphs, uint32_t count);
Cons32DeviceStatus text_measure(TextRun run, CoreRect *bounds);
Cons32DeviceStatus text_revision(TextRun run, uint32_t *out);
Cons32DeviceStatus text_draw(CoreFrame *frame, CoreView dst, TextRun run,
                             int32_t x, int32_t y, CoreInk ink);
Cons32DeviceStatus text_mask(CoreFrame *frame, TextRun run, TextMask *out);
Cons32DeviceStatus text_release(TextRun run);
Cons32DeviceStatus text_close(TextFont font);
```

## Font and run lifetime

1. `text_open` takes a complete 8 × 16 bitmap font. Pass 4,096 bytes of
   guest RAM, indexed by `16 * glyph + row`, or NULL for a snapshot of
   the current Font RAM through CORE. Rows run top to bottom and bit 7
   is the leftmost pixel. The library copies the bytes before returning.
   Reserve 1–256 atlas lines. Creation either obtains both copies and
   CPU bookkeeping or releases the partial allocation and reports failure.
2. `text_reserve` creates an empty run of fixed capacity 1–128 glyphs.
   The run owns a place in both atlas copies until release. Exceeding
   available space returns NO_SPACE. Keep the run and edit it between
   frames instead of reserving a fresh place on each draw.
3. `text_set` replaces the entire sequence. Copy exactly `count` bytes,
   with `count <= capacity`. A zero count accepts NULL. Every byte
   selects a glyph, including zero and newline. No implicit terminator,
   character decoding, line breaking, kerning or shaping occurs.
4. `text_measure` returns `{0, 0, 8 * count, 16}` even for an empty run.
   This is the cell extent, including spacing. Measurement never records
   work, uploads pixels or consumes a frame descriptor.
5. `text_reload` replaces the font from the same inputs as open and marks
   all its runs stale in both copies. Font RAM edits become visible only
   through an explicit reload. A failed reload retains the previous font.
6. `text_release` retires a run and its places when neither is pinned.
   `text_close` requires all runs released and both allocations idle.
   Return BUSY if any requirement fails. Successful destruction invalidates
   the handle. A new run must never inherit another run's valid pixels.

Edits increment the run's revision only if its length or bytes change.
A successful reload advances each run's revision even if the bytes match.
Start at one. `text_revision` reads this value without selecting an atlas
copy or freezing the run. Use it to skip `text_mask` entirely when a converted
texture is still valid. Invalidate cached conversions on counter wrap.
A cache key includes the run generation, revision,
conversion parameters, destination generation and device epoch.

## Atlas and publication

Each font uses two disjoint upload-page-aligned VRAM allocations. Each is
a 1 bpp surface 1,024 pixels wide, stride 128 bytes and height `16 * lines`.
One copy needs `2,048 * lines` bytes before page rounding. A line holds
128 glyphs. A 64 KiB upload page holds 32 lines. CORE must keep the
two sets of [upload pages](../devices/mmio-v14-upload.md#vram-pages-and-reference-masks)
disjoint even for small atlases.

A run reserves `4 * ceil(capacity / 4)` consecutive bytes on each of
the 16 rows of one line at a four-byte-aligned X byte offset. Do not
cross a line. Use the same position in both copies. For glyph index
`i` of a run, store its row byte at that offset plus `i`. Clear unused
bytes in the reserved place when rebuilding. Never draw the unused tail.

The first nonempty use of a font in a draft selects one copy for that
font. Prefer the copy opposite the previous accepted use. Reuse the same
selection for every run of the font in that draft. CORE checks page
availability at submission. A locked page can be read again when clean.
An upload to a locked page must wait or return BUSY under CORE's wait
policy. Never overwrite an in-flight copy or silently switch an exported
view to a different copy.

Track the last uploaded revision separately for each place and copy.

- Creation, reuse, content change or reload makes both copies stale.
  Position and ink changes leave both unchanged.
- Stage each referenced stale place once per selected copy, even if
  multiple operations refer to it. Finish required uploads before the
  first consumer. Separate glyph runs may share an atlas surface slot.
- A successful submission records the installed revisions and selected
  copy. BUSY permits retry of the same draft. Discard or refusal leaves
  affected places stale. An upload interrupted after the first row must
  cause the complete place to be rewritten before reuse.
- Changing a string once can therefore require two uploads across two
  frames. Once both copies are current, further draws need no glyph upload.
  A shorter string covers fewer pixels. The caller redraws any old tail
  on a persistent target.

## Drawing

`text_draw` appends an ordered mask expansion into a writable 8 bpp VRAM
view. The origin is the top left of the first cell, with signed 16-bit
range for each coordinate. Match [LIBDRAW expansion](libdraw-v1.md#pixel-results)
for all four logic modes and both opacity values. Use CORE's transfer
operation directly. Do not require LIBDRAW to be linked.

Clip at the destination edges without losing the source bit offset. A
nonempty visible run expands as one logical operation regardless of glyph
count. A valid empty or fully clipped draw records nothing, requests no flip
and leaves the run editable. For ordinary text the palette is the target's.
The separate display glyph plane and its controls remain CORE display state.

## Mask views

`text_mask` returns a read-only 1 bpp VRAM subview restricted to the
occupied run, with the atlas stride of 128 bytes. Its local area is
`{0, 0, 8 * count, 16}`. It grants no access to neighbouring places.
The caller cannot release, upload to or render into the view. Repeated
queries for the same run in one draft give the same region and revision.
An empty run returns a zero view and zero width with its current revision.
It reserves no frame resources.

The handle is valid only for recording into the issuing draft. It expires
when that draft ends, including on discard or loss. CORE retains the
underlying storage through publication. A visible draw or nonempty mask
freezes edits to the run and reload of its font until submit or discard.
A later CPU edit is legal while an earlier frame is rendering because
the submitted bytes remain pinned. Releasing the run still waits for its
last use to retire, returning BUSY until then.

### A glyph strip for the pixel processor

The [PP TEX instruction](../graphics/pixel-processor-v1.md#tex) samples
4 or 8 bpp input TRAM. A 1 bpp VRAM mask cannot be bound directly.
For a 16-glyph title, reserve a 128 × 16 scratch view in VRAM and a
matching 8 bpp input TRAM view. Each takes 2,048 bytes. The source has
256 useful bytes spread over 16 atlas rows.

```c
Cons32DeviceStatus title_texture(CoreFrame *frame, TextRun title,
                                 CoreView scratch, CoreView texture)
{
    TextMask mask;
    CoreInk ink = {1, 0, 1, 0};
    Cons32DeviceStatus status = text_mask(frame, title, &mask);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (mask.area.w != 128) {
        return CONS32_DEVICE_INVALID;
    }
    status = draw_expand(frame, scratch, 0, 0, mask.view, mask.area, ink);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    return core_load(frame, texture, scratch);
}
```

This application example also links [LIBDRAW](libdraw-v1.md). At setup
use [make_keyed](libpp-v1.md#keyed-texture) with the resident texture.
After `title_texture` succeeds, use the returned binding as `effect` in
the same draft. This draws the strip at the top left of a
[LIBSCENE world](libscene-v2.md#drawing-over-the-world).

```c
Cons32DeviceStatus title_overlay(CoreFrame *frame, SceneId world,
                                 CoreView target, CoreBinding effect)
{
    CoreRect area = {0, 0, 128, 16};
    Cons32DeviceStatus status = scene_begin_bands(frame, target, world);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    status = core_draw(frame, effect, area);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    return core_end_bands(frame);
}
```

Opaque expansion writes both zeros and ones, so reusing scratch cannot
leak pixels from an older title.
CORE orders the dependencies. Discard the draft on failure. On success the
caller can reuse the resident texture while the cache key and contents
remain valid. Moving or distorting the title alone requires no reconversion.

## Errors and acceptance tests

INVALID covers stale or foreign handles, malformed arrays, wrong formats,
invalid ink, unsupported dimensions and counts beyond capacity. NO_SPACE
indicates atlas fragmentation or a CORE budget shortage. Failed operations
leave previous run data and draft contributions intact. On LOST invalidate
both copies and exported views. Keep CPU font and run data. After restore
recreate atlas storage before use, re-upload needed places and rebuild
converted textures. If allocation fails, report NO_SPACE and allow retry.

- Use glyphs 0, 10 and 255 and a row containing 0x81. Verify bit order,
  negative X clipping by three pixels and opaque and transparent results
  against an independent pixel reference. Test widths 0, 1, 127 and 128 glyphs.
- Reserve several runs on one line. Grow and shrink one across a four-byte
  boundary, verify its neighbours and reject over-capacity edits atomically.
- Alternate copies through two accepted frames, then verify zero uploaded
  bytes for unchanged text. Edit one run. Check only that run uploads on
  each copy, including after a refused frame, a discard and a partial upload.
- Draw and export the same run, test a foreign frame and an expired view,
  and verify that BUSY protects an in-flight copy. Feed the exported mask
  through EXPAND, LOAD and TEX. Compare all pixels before and after reload
  and epoch loss, including zero bits on previously nonzero scratch.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
