/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

/* Temporary software path for the byte-at-a-time hardware COPY. A large
 * 8-bit bitmap is a managed texture. Limit the BANDS target to exactly the
 * clipped destination, so no border or row padding can be overwritten. */
#define COPY_MIN_PIXELS 4096u
#define TEX_LINEAR 0x10000000u
#define INDEX_OUT 0x5c000000u
#define INDEX_KEY 0x40080000u
#define INDEX_LOAD 0x4c080000u
#define MANAGED_INPUT 0x80000213u
#define BIND_INPUT 0x10000000u
#define BIND_PROGRAM 0x11000000u
#define BEGIN_BANDS 0x22010000u
#define DRAW_RECT 0x20020000u
#define END_BANDS 0x23000000u
#define BANK_BYTES 32768u

static bool eligible(Gfx2Copies *c, const Gfx2Transfer *t)
{
    bool backdrop = c->fill == t->destination && c->xy == t->dst_xy && c->size == t->size;
    c->fill = 0;
    if (t->op == GFX2_OP_FILL && !t->mode && t->color <= 255) {
        c->fill = t->destination;
        c->xy = t->dst_xy;
        c->size = t->size;
        c->color = t->color;
    }
    if (t->op != GFX2_OP_COPY && !(t->op == GFX2_OP_KEY && backdrop && t->color <= 255)) {
        return false;
    }
    uint32_t w = t->size & 65535u;
    uint32_t h = t->size >> 16;
    return !t->mode && t->destination == GFX2_SLOT_RASTER &&
           t->source >= GFX2_SLOT_OWNER_SURFACES && t->source < GFX2_SLOT_SCENE_SURFACES &&
           c->used < GFX2_COPY_VIEWS && w >= 32 && w <= 1024 && h <= 768 && w * h >= COPY_MIN_PIXELS;
}

/* The input and raster are disjoint by construction. Display pages are
 * never legal managed textures. Leave front-page and overlapping blits alone. */
bool gfx2_copy_program(Gfx2Copies *c, const Gfx2SurfaceKey *keys, uint32_t stride,
                       const Gfx2Transfer *t, uint32_t slot, uint32_t *code, uint32_t *list)
{
    if (!eligible(c, t)) {
        return false;
    }
    const Gfx2SurfaceKey *src = &keys[t->source - GFX2_SLOT_OWNER_SURFACES];
    if (src->word3 != GFX2_SURFACE_WORD3(GFX2_FORMAT_8BPP, 0)) {
        return false;
    }
    uint32_t from = GFX2_SLOT_SCENE_SURFACES + c->used;
    uint32_t src_base = src->base + (t->src_xy >> 16) * src->stride + (t->src_xy & 65535u);
    uint32_t dst_base = (t->dst_xy >> 16) * stride + (t->dst_xy & 65535u);
    Gfx2SurfaceKey input = {src_base, t->size, src->stride, MANAGED_INPUT};
    uint32_t raster = GFX2_SURFACE_WORD3(GFX2_FORMAT_8BPP, GFX2_ROLE_RASTER_BACK);
    Gfx2SurfaceKey target = {dst_base, t->size, stride, raster};
    c->views[c->used++] = input;
    c->views[c->used++] = target;

    /* A fresh band has no destination history. For a keyed copy only
     * reconstruct a known solid background from the preceding fill. */
    for (uint32_t i = 0; i < 10; i++) {
        code[i] = 0;
    }
    bool key = t->op == GFX2_OP_KEY;
    if (key) {
        code[1] = INDEX_LOAD | c->color;
        code[3] = INDEX_OUT;
        code[4] = TEX_LINEAR;
        code[5] = INDEX_KEY | t->color;
        code[7] = INDEX_OUT;
    } else {
        code[0] = TEX_LINEAR;
        code[1] = INDEX_OUT;
    }
    /* A previous blit may have produced this texture. A following transfer
     * may read the destination or overwrite the source. Keep both ordered. */
    uint32_t width = t->size & 65535u;
    list[0] = GFX2_FENCE;
    list[1] = BIND_INPUT | (from << 8);
    list[2] = BIND_PROGRAM | (key ? 3u << 8 : 0u) | slot;
    list[3] = BEGIN_BANDS | (from + 1);
    list[4] = BANK_BYTES / ((width + 3u) & ~3u);
    list[5] = DRAW_RECT;
    list[6] = 0;
    list[7] = t->size;
    list[8] = END_BANDS;
    list[9] = GFX2_FENCE;
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
