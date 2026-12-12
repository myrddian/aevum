/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"

/* One resident display list. S0 is the tileset throughout, S1 and S2 hold the visible maps.
 * The first opaque draw defines every pixel, including palette index zero. */
#define TILE 0x20020000u
#define TILE_UPPER 0x20040000u
#define SPR 0x30000000u
#define KEY_ZERO 0x40080000u
#define OUT 0x5c000000u
#define PROG_ONE 0x11000000u
#define PROG_TWO 0x11000100u
#define DRAW 0x20020000u
#define DRAWD 0x21000000u
#define BANDS 0x22010000u
#define ENDB 0x23000000u
#define SURF(slot, binding) (0x10000000u | ((slot) << 8) | (binding))
#define UNIL 0x13010000u

typedef struct {
    uint32_t words[32 + CONS32_SCENE_SPRITES];
    uint32_t used, size;
} SceneList;

static Cons32DeviceStatus programs(const Cons32Scene *config)
{
    static const uint32_t opaque[16] = {TILE, OUT};
    static const uint32_t keyed[16] = {TILE, KEY_ZERO, 0, OUT};
    static const uint32_t upper[16] = {TILE_UPPER, KEY_ZERO, 0, OUT};
    static const uint32_t sprite[16] = {SPR, KEY_ZERO, 0, OUT};
    uint32_t background[16] = {0, 0x4c080000u | config->backdrop, 0, OUT};
    /* The LOAD used a byte surface. The same extent is now 4 bpp. */
    uint32_t atlas[16] = {0, CONS32_SCENE_XY(64, config->tile_count), 32, 0x80000012u};
    SCENE_TRY(g2_raw_slot(SCENE_TILES, atlas));
    SCENE_TRY(g2_raw_slot(SCENE_BASE, opaque));
    SCENE_TRY(g2_raw_slot(SCENE_KEYED, keyed));
    SCENE_TRY(g2_raw_slot(SCENE_KEYED_UPPER, upper));
    SCENE_TRY(g2_raw_slot(SCENE_SPR, sprite));
    return g2_raw_slot(SCENE_BACKDROP, background);
}

static void rectangle(SceneList *list, uint32_t program)
{
    list->words[list->used++] = program;
    list->words[list->used++] = DRAW;
    list->words[list->used++] = 0;
    list->words[list->used++] = list->size;
}

static uint32_t dimension(uint32_t cells)
{
    return cells == 32 ? 0 : (cells == 64 ? 1 : 2);
}

static Cons32DeviceStatus layers(SceneList *list, const Cons32Scene *config, uint32_t rows)
{
    /* A higher opaque layer hides all lower layers. A keyed base needs a clear
     * because the previous band can leave arbitrary bytes in the output buffer. */
    uint32_t first = 0;
    if (config->layer_count == 2 && config->layers[1].flags == CONS32_SCENE_OPAQUE) {
        first = 1;
    }
    /* Bind once outside BANDS. When both maps use the reset value of U17,
     * each draw only has to reload the scroll word U16. */
    uint32_t uniforms_arg = 16;
    for (uint32_t i = first; i < config->layer_count; i++) {
        const Cons32SceneLayer *layer = &config->layers[i];
        list->words[list->used++] = SURF(SCENE_MAP + i, 1u + i - first);
        if (layer->width != 32 || layer->height != 32 || layer->block) {
            uniforms_arg |= 1u << 8;
        }
    }
    list->words[list->used++] = BANDS | SCENE_RASTER;
    list->words[list->used++] = rows;
    if (!config->layer_count || !config->layers[first].flags) {
        rectangle(list, PROG_TWO | SCENE_BACKDROP);
    }
    for (uint32_t i = first; i < config->layer_count; i++) {
        const Cons32SceneLayer *layer = &config->layers[i];
        uint32_t control =
            dimension(layer->width) << 4 | dimension(layer->height) << 6 | layer->block << 8;
        uint32_t uniforms[16] = {0, control};
        SCENE_TRY(g2_raw_slot(SCENE_SCROLL + i, uniforms));
        uint32_t keyed = i == first ? SCENE_KEYED : SCENE_KEYED_UPPER;
        list->words[list->used++] = UNIL | (SCENE_SCROLL + i);
        list->words[list->used++] = uniforms_arg;
        rectangle(list, layer->flags ? (PROG_ONE | SCENE_BASE) : (PROG_TWO | keyed));
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus scene_compile(const Cons32Scene *config, uint32_t output_bytes)
{
    static const uint32_t disabled[16] = {0};
    SceneList list;
    uint32_t width = config->mode == CONS32_G2_640 ? 640u : 1024u;
    uint32_t height = config->mode == CONS32_G2_640 ? 480u : 768u;
    list.size = CONS32_SCENE_XY(width, height);
    list.used = 0;
    SCENE_TRY(programs(config));
    list.words[list.used++] = SURF(SCENE_TILES, 0);
    SCENE_TRY(layers(&list, config, output_bytes / width));
    if (config->sprite_count) {
        list.words[list.used++] = PROG_TWO | SCENE_SPR;
        for (uint32_t i = 0; i < config->sprite_count; i++) {
            SCENE_TRY(g2_raw_slot(SCENE_SPRITES + i, disabled));
            list.words[list.used++] = DRAWD | (SCENE_SPRITES + i);
        }
    }
    list.words[list.used++] = ENDB;
    list.words[list.used++] = 0;
    return g2_raw_words(0, list.words, list.used);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
