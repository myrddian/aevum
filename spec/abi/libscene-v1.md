<!--
Copyright (c) 2026 Enzo Reyes.
Licensed under the GNU General Public License, version 3 or any later version.
Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
See LICENSE for the terms governing use, modification, and redistribution.
-->

# LIBSCENE guest ABI, version 1

LIBSCENE is an optional guest library for native V2 programs. Include
[`cons32_scene.h`](../../compiler/runtime/include/cons32_scene.h) and link
`LIBSCENE.O` then `LIBG2.O`. The V2 system image installs both under `/SYS/LIB`.
The [guest benchmark](../../tests/benchmarks/libscene/main.c) is a complete example.

## Drawing model

The library owns one [LIBG2 raw session](libg2-v1.md#raw-list-mode). It draws the whole
raster back page with [TILE and SPR](../graphics/pixel-processor-v1.md#tile), in bands
of `floor(output TRAM bytes / raster width)` rows. The raster flip publishes the frame.
The fixed 640-stride composition plane stays unused. V1 scene records, sprite sample
limits and drop rules belong to LIBGFX.

Opening loads the atlas and maps through a temporary VRAM asset, waits for the LOADs to
publish, then releases that asset. The input arrays can be reused on return. The library
installs the render list and programs once. It keeps the assets in TRAM until close or
loss of the session. No atlas streaming, map edits, affine transforms or offscreen
destinations are provided in v1.

## Records

All fields occupy one guest word except the two inline layer records. Use normal C
alignment and keep each input stable during its call.

| Record | Fields in order |
| --- | --- |
| `Cons32Scene` | `mode`, `tiles`, `tile_count`, `layer_count`, `sprite_count`, `backdrop`, `layers[2]` |
| `Cons32SceneLayer` | `cells`, `width`, `height`, `block`, `flags` |
| `Cons32SceneSprite` | signed `x` and `y`, then `tile`, `width`, `height`, `bank`, `flags` |

- Mode is `CONS32_G2_640` (640 × 480) or `CONS32_G2_1024` (1024 × 768).
  The backdrop is a raster palette index from 0 to 255.
- `tiles` points to 1–4,096 contiguous 8 × 8 tiles. Each takes 32 bytes, low nibble
  first. All tiles must fit in input TRAM. The minimum configuration holds 2,048 tiles.
- Zero to two layers draw bottom first. Each `cells` array is a row-major map of
  little-endian 16-bit entries. Width and height independently take 32, 64 or 128
  tiles. All maps together must fit in map RAM (16 KiB minimum). Bits 0–9 select
  a tile relative to `1024 * block`, bits 10 and 11 flip X and Y, and bits 12–15
  select the bank. The block must start inside the atlas. Out-of-range tile samples
  give zero. `CONS32_SCENE_OPAQUE` writes zeros, allowing the compiler to omit all
  lower draws. With zero flags, index zero leaves the previous pixel intact.
- Zero to 128 sprite slots draw in ascending order above the layers. The last
  enabled slot is on top. Coordinates are signed 16-bit pixels at the top left,
  clipped to the raster. The rectangle uses 1–64 tiles per dimension in row-major
  order from `tile` and must fit the atlas. The bank is 0–15. Flags may combine
  `CONS32_SCENE_FLIP_X` and `CONS32_SCENE_FLIP_Y`. Texel zero is transparent.
  Each reserved slot costs a DRAWD per band even when hidden.

## Calls

All return `Cons32DeviceStatus`. Use the opening task throughout. Set the raster
palette with `g2_palette_set`. LIBSCENE owns the working set and TRAM. Leave raw
calls and the LIBG2 session lifecycle to the library.

| Call | Effect |
| --- | --- |
| `scene_open(const Cons32Scene *config)` | Claims the display, loads assets and compiles. Scroll starts at zero and all slots start hidden. |
| `scene_scroll(uint32_t layer, int32_t x, int32_t y)` | Adds these offsets to screen coordinates when sampling the map. Offsets wrap at the map dimensions. |
| `scene_sprite(uint32_t slot, const Cons32SceneSprite *sprite)` | Replaces a descriptor, including its position. NULL disables it. |
| `scene_move(uint32_t slot, int32_t x, int32_t y)` | Sets absolute position without changing visibility or art. |
| `scene_move_many(uint32_t first, const uint32_t *xy, uint32_t count)` | Moves consecutive slots from packed positions without changing visibility or art. |
| `scene_submit(uint32_t *fence)` | Applies pending position edits and commits a single raster flip. The output is a LIBG2 fence. |
| `scene_close(void)` | Ends the LIBG2 session. The graphics claim stays with the task until it exits. |

Use `CONS32_SCENE_XY(x, y)` for each bulk position. It packs the low 16 bits
of X and Y into the low and high halves of one word. Supply signed 16-bit
coordinates. Values outside that range truncate during packing. The scalar
`scene_move` checks the range of its 32-bit arguments.

For example, this moves sprite 3 partly off the left edge and sprite 4 near it.

```c
uint32_t pair[2] = {CONS32_SCENE_XY(-4, 60), CONS32_SCENE_XY(12, 60)};
Cons32DeviceStatus status = scene_move_many(3, pair, 2);
```

The call validates the complete range and word-aligned RAM buffer before editing
any slot. A zero count accepts NULL and permits `first == sprite_count`.
The input can be reused immediately. Bulk and scalar moves can overlap.
Repeated moves and scrolls coalesce by slot, with the last edit winning.
A replacement supersedes an earlier move. An unchanged submission writes no position words. Every submission still
commits and renders the full picture. To pipeline, wait for
`g2_frame_wait(fence, CONS32_G2_STARTED, timeout)` before submitting the next
frame. To observe the new pixels, wait for `CONS32_G2_PUBLISHED`.

Invalid records or indices return INVALID. An oversized resident set returns NO_SPACE.
LIBG2 ownership, commit and wait errors propagate. A second open returns BUSY.
Once the task has acquired graphics, even an error during setup can consume its
one claim. A LOST session has lost its resident data. Close and start a fresh task
to load it again. Position setters only queue CPU edits, so device loss may first
surface at submission.

<!--
SPDX-FileCopyrightText: 2026 Enzo Reyes
SPDX-License-Identifier: GPL-3.0-or-later
-->
