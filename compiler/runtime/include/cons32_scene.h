/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_SCENE_H
#define CONS32_SCENE_H

#include <cons32_g2.h>

/* LIBSCENE v1. Link LIBSCENE.O and LIBG2.O. See spec/abi/libscene-v1.md. */
#define CONS32_SCENE_SPRITES 128u
#define CONS32_SCENE_OPAQUE 1u
#define CONS32_SCENE_FLIP_X 4u
#define CONS32_SCENE_FLIP_Y 8u

typedef struct {
    const uint16_t *cells;  /* Row-major V2 map entries. */
    uint32_t width, height; /* Each 32, 64 or 128 tiles. */
    uint32_t block;         /* Tile base in units of 1024 tiles. */
    uint32_t flags;         /* OPAQUE writes index zero. Otherwise zero is transparent. */
} Cons32SceneLayer;

typedef struct {
    uint32_t mode;        /* CONS32_G2_640 or CONS32_G2_1024 */
    const uint8_t *tiles; /* 32 bytes per 8x8 tile, low nibble first. */
    uint32_t tile_count;
    uint32_t layer_count, sprite_count, backdrop;
    Cons32SceneLayer layers[2]; /* Bottom first. */
} Cons32Scene;

typedef struct {
    int32_t x, y;                 /* Top left, signed 16-bit pixel coordinates. */
    uint32_t tile, width, height; /* First tile and dimensions in tiles. */
    uint32_t bank, flags;
} Cons32SceneSprite;

/* Open owns the LIBG2 session, loads resident assets and compiles the list once.
 * Set the raster palette with g2_palette_set. Sprite slots start disabled. */
Cons32DeviceStatus scene_open(const Cons32Scene *scene);
Cons32DeviceStatus scene_close(void);
Cons32DeviceStatus scene_scroll(uint32_t layer, int32_t x, int32_t y);
Cons32DeviceStatus scene_sprite(uint32_t slot, const Cons32SceneSprite *sprite); /* NULL hides. */
Cons32DeviceStatus scene_move(uint32_t slot, int32_t x, int32_t y);
/* Packed signed 16-bit (x, y) pairs for consecutive slots. */
#define CONS32_SCENE_XY(x, y) (((uint32_t)(x) & 0xffffu) | ((uint32_t)(y) << 16))
Cons32DeviceStatus scene_move_many(uint32_t first, const uint32_t *xy, uint32_t count);
/* Wait for STARTED to pipeline, PUBLISHED for visibility, using g2_frame_wait. */
Cons32DeviceStatus scene_submit(uint32_t *fence);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
