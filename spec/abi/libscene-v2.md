<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# LIBSCENE v2 · Tilemaps and sprites on a CORE frame

**Guest ABI · 13 December 2026.** This is the first managed scene
interface under [ADR 0040](../../docs/adr/0040-graphics-core-and-g2.md).
[LIBSCENE v1](libscene-v1.md) remains the standalone interface. The
[CORE recording contract](../../docs/superpowers/specs/2026-12-13-graphics-core-and-g2-design.md#specialist-recording-contract)
defines shared types, status codes, ownership, frame order and recovery.

A scene owns its map configuration, scroll offsets, sprite records and
prepared drawing commands. The application owns the atlas, maps, destination
and frame. Up to four scenes can share a context and an atlas. LIBSCENE never opens the
device, reserves a private range of hardware slots or submits a frame.

## Interface

The `<cons32_scene2.h>` includes `<cons32_gfxcore.h>` and shares
the [v1 sprite record, packing macro and flag definitions](../../compiler/runtime/include/cons32_scene.h)
through [cons32_sprite.h](../../compiler/runtime/include/cons32_sprite.h). No v1 entry point
changes signature. The managed calls use explicit IDs so two worlds can
coexist. Link the managed LIBSCENE implementation with CORE.

```c
typedef uint32_t SceneId;

typedef struct {
    CoreView cells;
    uint32_t width, height, block, flags;
} SceneLayer;

typedef struct {
    CoreView tiles;
    uint32_t tile_count, layer_count, sprite_count, backdrop;
    SceneLayer layers[2];
} SceneConfig;

Cons32DeviceStatus scene_attach(CoreContext ctx, const SceneConfig *config,
                                SceneId *out);
Cons32DeviceStatus scene_rebind(SceneId id, CoreView tiles,
                                const CoreView *maps, uint32_t count);
Cons32DeviceStatus scene_set_scroll(SceneId id, uint32_t layer, int32_t x, int32_t y);
Cons32DeviceStatus scene_set_sprite(SceneId id, uint32_t slot,
                                    const Cons32SceneSprite *sprite);
Cons32DeviceStatus scene_set_position(SceneId id, uint32_t slot, int32_t x, int32_t y);
Cons32DeviceStatus scene_set_positions(SceneId id, uint32_t first,
                                       const uint32_t *xy, uint32_t count);
Cons32DeviceStatus scene_layer_program(SceneId id, uint32_t layer, CoreBinding binding);
Cons32DeviceStatus scene_sprite_program(SceneId id, CoreBinding binding);
Cons32DeviceStatus scene_begin_bands(CoreFrame *frame, CoreView target, SceneId id);
Cons32DeviceStatus scene_render(CoreFrame *frame, CoreView target, SceneId id);
Cons32DeviceStatus scene_detach(SceneId id);
```

`SceneLayer` occupies five words and `SceneConfig` fifteen. A live SceneId
is nonzero and belongs to one context. Detach invalidates its generation.
All fields of unused layer records are ignored.

## Creation and residency

Attach copies the configuration, validates every view and reserves CPU
storage for the configured capacity. It returns a new scene with scroll
offsets zero and all sprites disabled. An unsuccessful attach leaves no
partial scene. Every borrowed view must belong to the same context.

| Input | Required representation |
| --- | --- |
| Tiles | Input TRAM, 4 bpp, width 64 pixels, height `tile_count`, stride 32 bytes. Each row stores one packed 8 × 8 tile, low nibble first. |
| Tile count | 1–4,096, subject to input TRAM capacity. The minimum 64 KiB fits 2,048 tiles if otherwise empty. |
| Layers | Zero to two, bottom first. Each width and height is independently 32, 64 or 128 cells. |
| Cells | Map RAM byte view, width and stride `2 * width`, height in cells. Little-endian 16-bit entries in row-major order. |
| Block | Base in 1,024-tile units. Its first tile must lie inside the atlas. |
| Layer flags | Zero for keyed or `CONS32_SCENE_OPAQUE` (1) for opaque. All other bits are invalid. |
| Sprite count | Zero to 128 reserved slots. A disabled slot still consumes descriptor and command capacity. |
| Backdrop | Index 0–255 in the destination palette. |

The caller stages bytes in VRAM and records `core_load` into the shared
resident views before the first consumer. An earlier published load also
suffices. A scene never uploads or streams art implicitly. For a map edit,
load matching byte subviews of the changed rows ahead of the next render.
Changing contents in place preserves the binding. Subsequent readers see
the new bytes in frame order. The application must arrange separate storage
when two draws need different versions at the same time.

Rebind replaces the atlas and all map views together, preserving dimensions,
sprite state and scroll. Count must equal `layer_count`. A zero count accepts
NULL. Check all inputs before changing any binding. A different layout or
sprite capacity needs a new scene. A released view invalidates the prepared
binding. Rendering with it returns INVALID until rebind. Detach returns
only scene-owned storage. It never releases the caller's views.

## Editing

- **Scroll.** Add the signed pixel offsets to destination-local coordinates
  when sampling. Wrap each axis at eight times its map dimension. Reduce
  modulo the map extent before addition to avoid signed overflow.
- **Sprite.** Use the [v1 record](libscene-v1.md#records). Coordinates are
  signed 16-bit pixel positions of the top left. Width and height are each
  1–64 tiles. The contiguous row-major range starting at `tile` must fit
  the atlas. Bank is 0–15. Only FLIP_X and FLIP_Y are valid flags. A non-NULL
  record replaces and enables the slot. NULL hides it and clears its record.
- **Position.** The scalar call rejects coordinates outside −32,768 through
  32,767. The array call consumes consecutive packed `CONS32_SCENE_XY(x,y)`
  words, X low and Y high. Each half is signed. Packing truncates to 16 bits.
  Require `first <= sprite_count` and `count <= sprite_count - first`.
  Check the complete buffer before editing. Zero count accepts NULL. A move
  preserves visibility, art and size.
- **Ordering.** Indices start at zero. Overlapping edits take effect in
  call order. A replacement overrides a pending move. Do not revisit unchanged
  slots on submit. An unchanged render can reuse every parameter word.

## Rendering and composition

`scene_render` appends a full draw into an 8 bpp VRAM view, 1–1,024 pixels
wide, subject to the device height and frame limits. Targets include the
raster back role, scene back role and offscreen storage. A subview supplies
an unscaled viewport. Its origin is (0, 0) for scroll and sprite calculations.
Clip every draw to that view. Preserve pixels outside it. The application is
responsible for the rest of a displayed back page.

1. Establish the entire target. Begin with the highest built-in opaque
   layer and omit everything below it. Otherwise draw the backdrop.
2. Draw surviving layers in ascending order using [TILE](../graphics/pixel-processor-v1.md#tile).
   Cell bits 0–9 select the tile within the block, bits 10 and 11 flip X
   and Y, and bits 12–15 select the palette bank. An unavailable tile
   samples zero. Opaque layers write zero. Keyed layers skip it.
3. Draw enabled slots in ascending order using [SPR](../graphics/pixel-processor-v1.md#spr).
   Zero texels are transparent. Later slots cover earlier ones. There is
   no implicit sprite dropping. CORE rejects a frame that exceeds capacity.
4. Finish all band stores before a later overlapping transfer such as
   [draw_fill](libdraw-v1.md#interface) or [text_draw](libtext-v1.md#interface).
   A second full scene on the same target establishes its own backdrop.

Use the target stride and role supplied by CORE. A 1024 × 768 world targets
the raster or offscreen storage. The display scene plane remains limited
to 640 × 480. Scale, affine transforms, pivots, interleaved priorities and
automatic asset streaming are outside this revision.

## Custom pixel programs

LIBSCENE creates its built-ins through [CORE's program interface](libgfxcore-pp-v1.md).
It can ship constant instruction pairs without a runtime dependency on
[LIBPP](libpp-v1.md). The default opaque layer runs TILE.LIN and OUT in
one pair. Keyed layers and sprites run TILE.LIN or SPR.LIN with KEY against
zero, then NOP with OUT. These are the [raw fixture's programs](../../tests/benchmarks/libscene/raw.c).

Use `scene_layer_program` for one configured layer and
`scene_sprite_program` for the complete sprite batch. Pass zero to restore
the built-in. A custom program replaces all sampling, keying and output
logic for that draw. Retain the geometry, clipping, order, sprite descriptors
and bulk position updates. Never infer full coverage from the layer's
OPAQUE flag while an override is installed. A custom KEY or DST can expose
the background even on that layer.

| Input | Supplied by LIBSCENE | Supplied by the effect binding |
| --- | --- | --- |
| S0–S2 | S0 atlas, S1 lower map and S2 upper map where present | None |
| S3–S7 | None | Additional views |
| U0–U15 | None | General parameters and optional row overrides within this range |
| U16–U17 | Current layer scroll and control, zero for sprites | None |
| U18–U27 | Identity matrix, zero reference, sprite words from DRAWD or zero for layers | None |
| T0–T3 | None | Remaps |

Validate the combined inputs on installation. Reject a foreign binding,
an explicit assignment to a scene input, a missing map, a row override
crossing U15 or incompatible uses of a borrowed view. Leave the old
selection intact on error. The binding is borrowed until replacement or
detach. Changing it does not edit the scene's own inputs. Check changed
revisions again on render. Capture each selected revision on first render
and reuse it for repeated renders of this scene in the draft. New values
apply to the next draft. A program change can rebuild the prepared layout.
An ordinary move must still patch only the sprite position.

For example, install this program as the sprite binding with a palette
translation in T0. KEY examines the original sample, so even a nonzero
entry at T0[0] leaves transparent texels untouched.

```c
Cons32DeviceStatus tinted_sprites(PPProgram *p)
{
    pp_begin(p);
    pp_emit(p, pp_spr_lin(0, 0), pp_key(0, 0));
    pp_emit(p, pp_nop(), pp_alu_i(PP_REMAP, 0, 0, 0));
    pp_emit(p, pp_nop(), pp_out(0));
    return pp_end(p);
}
```

This application example uses LIBPP. Pass the result to `core_program`,
create the binding with `core_bind`, set T0 with `core_bind_remap` and
install it with `scene_sprite_program`. The entire batch shares one remap.

### Drawing over the world

`scene_begin_bands` records the same world as `scene_render` and leaves
its [band group](libgfxcore-pp-v1.md#recording-and-composition) open.
Append `core_draw` calls, then `core_end_bands`. A keyed draw can leave
scene pixels visible and a DST fetch can read them before the band store.
Use `scene_render` for an atomic begin and end with no extra draws.
Both calls require a draft outside a group and freeze the scene on success.

### A viewport inside a HUD

At setup, create a 320 × 192 subview at (16, 48) of a raster back view.
Use the subview as `pitch` for this call. Position (0, 0) now refers to
raster pixel (16, 48). A sprite at (−1, 0) loses its first column. The
HUD can use the parent view before or after the call in application order.

```c
Cons32DeviceStatus record_pitch(CoreFrame *frame, SceneId world, CoreView pitch,
                                 const uint32_t *players, uint32_t count)
{
    Cons32DeviceStatus status = scene_set_positions(world, 0, players, count);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    return scene_render(frame, pitch, world);
}
```

The slots must already contain enabled sprite records to show the players.
The caller can reuse the packed array on return. The viewport borrows the
parent page and requires no intermediate render or copy.

## Compiled replay

Record one built-in `scene_render` into a CORE draft and call
[`core_compile`](libgfxcore-v1.md#optional-compiled-lists) to retain it.
The scene must remain attached. The list captures the target, programs,
map configuration and slot layout. Scrolls, positions, sprite replacements
and enables follow the live scene. A replayed draft freezes edits until
submission or discard. An accepted direct replay consumes pending edits.
Failed submissions and discarded drafts preserve them.

A rebind, a change of program selection or detach invalidates lists
referring to that scene. Recompile after changing its layout. Use normal
recording for scene program overrides and `scene_begin_bands`.

On a stable layout, a move only patches word zero. An eight-pixel multiple
spans one more four-pixel group at unaligned X than at aligned X. CORE
caches both dispatch costs with the actual per-band rounding for that Y
and geometry. A move outside the cached horizontal interval or to a new Y
uses the clipping and band calculation again. Shape and target changes
invalidate the corresponding costs.

The first contiguous run of changed positions can be recorded by its first
slot and count. A later overlapping edit, gap or replacement expands the
run into individual dirty indices before merging the new edit. Moving a
sprite back to its installed position writes no descriptor word. Both
representations retain their edits across a discarded draft.

## State and failures

The first successful render freezes that scene's edits, rebind and detach
until the draft is submitted or discarded. These operations return BUSY
while frozen. Repeated renders with the captured state are permitted.
After acceptance the caller can edit CPU state for the next frame while
CORE retains the submitted resources. Discard keeps the edited state.
A refused commit or partially written bank cannot mark an edit as installed.

Invalid inputs return INVALID without changing scene state. Insufficient
storage or frame capacity returns NO_SPACE. On LOST invalidate resident
bindings and all installed-word assumptions. After CORE restore, rebind
and reload art. Replace each lost override or explicitly reset it to zero
before rendering. Preserve CPU-side sprite and scroll values. A scene with
missing bindings can still be detached.

## Acceptance tests

- Compare the [cached raw fixture](../../tests/benchmarks/libscene/raw.c)
  and managed rendering pixel for pixel at 640 × 480 and 1024 × 768.
  Compare unchanged, one mover and 16 movers over 120 frames. Count list
  and descriptor writes separately. Pure moves must leave the list intact.
- Exercise no layers, an opaque upper layer, map wrapping at negative
  coordinates, both flips, clipping at all four edges and slot 127.
  Verify failed arrays leave the first slot untouched and last edits win.
- Share one atlas between two scenes in disjoint viewports. Detach one,
  edit a row of the other's map and verify the neighbouring pixels and
  shared atlas. Reject stale bindings after release and after an epoch change.
- Record the world, HUD and score in one frame. Check one accepted commit,
  the target flip mask, output pixels and BUSY on edits while frozen.
  Discard and retry the same changes without a lost update.
- Override an opaque upper layer with a keyed program. Verify the lower
  layer shows through holes. Remap all sprites, move 16 in bulk and check
  unchanged list words. Restore defaults and compare with raw pixels.
  Reject assignment to S0 and row overrides spanning U15 and U16.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
