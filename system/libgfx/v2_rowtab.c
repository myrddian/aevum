/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "v2_hold.h"

#include <cons32_gfx2.h>
#include <stdlib.h>
#include <string.h>

/* The scene Copper (spec/abi/libgfx-v3-frames.md#the-scene-copper). The first 256-byte
 * row of scene staging belongs to odd map entries. The two narrow tables each need at most
 * 480 words, rounded up to 512. BG1 can take eight words a row. */
#define TABLE_BASE (GFX2_SCENE_STAGING + GFX2_EXTENT_ROW)
#define TABLE_STEP 2048u
#define MOVE_ROW(code) ((code) & 1023u)
#define MOVE_TARGET(code) (((code) >> 10) & 1023u)

static SceneCopper *list;
static Gfx2RowTable tables[3];

/* Only the moves belong to the submitted scene. Rebuild all expanded tables on replay. */
void gfx2_copy_copper(SceneCopper *copy)
{
    copy->count = list ? list->count : 0;
    copy->height = 0;
    if (copy->count) {
        (void)__builtin_movew(copy->moves, list->moves, 2u * list->count);
    }
}

SceneCopper *gfx2_exchange_copper(SceneCopper *replacement)
{
    SceneCopper *before = list;
    list = replacement;
    gfx2_rowtabs_forget();
    return before;
}

/* The Display Copper selection can still be pending between frame completion and the blank
 * that publishes it. The caller checks that the request itself still stands. */
bool gfx2_display_deferred(void)
{
    return CONS32_GFX2_FRAME_STATE(*CONS32_GFX2_STATUS) != CONS32_GFX2_FRAME_IDLE;
}

/* A lessee may have overwritten staging. Keep the owner's moves for the next submit. */
void gfx2_rowtabs_forget(void)
{
    memset(tables, 0, sizeof(tables));
}

void gfx2_copper_reset(void)
{
    if (list != NULL) {
        free(list);
        list = NULL;
    }
    gfx2_rowtabs_forget();
}

/* A new draft, including a display draft, may overwrite the builder as soon as this returns.
 * An unchanged list keeps the tables already in staging. Disabling leaves a draft open. */
Cons32DeviceStatus gfx2_copper_select(bool commit)
{
    uint32_t count = commit ? gfx_copper_draft.count : 0;
    uint32_t bytes = count * 2u * sizeof(uint32_t);
    Cons32DeviceStatus status = gfx_scene_guard();

    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (count == 0) {
        gfx2_copper_reset();
    } else {
        if (list == NULL) {
            list = malloc(sizeof(SceneCopper));
            if (list == NULL) {
                return CONS32_DEVICE_NO_SPACE;
            }
            list->count = 0;
        }
        if (list->count != count || memcmp(list->moves, gfx_copper_draft.words, bytes) != 0) {
            memcpy(list->moves, gfx_copper_draft.words, bytes);
            list->count = count;
            list->height = 0;
            gfx2_rowtabs_forget();
        }
    }
    if (commit) {
        gfx_copper_draft.open = false;
    }
    return CONS32_DEVICE_OK;
}

const Gfx2RowTable *gfx2_rowtab(uint32_t index)
{
    return &tables[index];
}

bool gfx2_rowtab_need(uint32_t index)
{
    const Gfx2RowTable *table = &tables[index];
    Gfx2Run run;

    return table->words == 0 || gfx2_need(GFX2_SPACE_INPUT, table->source,
                                          4u * table->height * table->words, false, &run);
}

/* Targets 0, 1 and 2 name each table's first word. The remaining six name BG1's words 2
 * to 7, skipping its control word. Moves are in row order, including ties. */
static uint32_t apply_moves(uint32_t index, uint32_t at, uint32_t y, uint32_t *values)
{
    while (at < list->count && MOVE_ROW(list->moves[2u * at]) == y) {
        uint32_t target = MOVE_TARGET(list->moves[2u * at]);
        uint32_t value = list->moves[2u * at + 1u];
        if (target == index) {
            values[0] = value;
        } else if (index == 2u && target >= CONS32_COPPER_BG1_PA) {
            values[target - 1u] = value;
        }
        at++;
    }
    return at;
}

/* Fill one window at a time. Invalidate before the first write, including for a partial
 * upload. The next submit retries the whole table on failure. */
static Cons32DeviceStatus expand(uint32_t index, uint32_t height, uint32_t words,
                                 const uint32_t *initial)
{
    Gfx2RowTable *table = &tables[index];
    uint32_t values[8];
    uint32_t at = 0, used = 0, dest = TABLE_BASE + TABLE_STEP * index;

    if (table->height == height && table->words == words &&
        memcmp(list->initial[index], initial, 4u * words) == 0) {
        return CONS32_DEVICE_OK;
    }
    table->words = 0;
    table->source = dest;
    gfx2_residency_touch(dest, 4u * height * words);
    memcpy(values, initial, 4u * words);
    if (words == 8u) {
        values[1] &= ~0x700u; /* tile base zero, as in the uniform slot */
    }
    for (uint32_t y = 0; y < height; y++) {
        at = apply_moves(index, at, y, values);
        for (uint32_t i = 0; i < words; i++) {
            list->chunk[used++] = values[i];
        }
        if (4u * used == sizeof(list->chunk) || y + 1u == height) {
            Cons32DeviceStatus status =
                gfx2_upload(dest, (const uint8_t *)list->chunk, 4u * used, NULL);
            if (status != CONS32_DEVICE_OK) {
                return status;
            }
            dest += 4u * used;
            used = 0;
        }
    }
    memcpy(list->initial[index], initial, 4u * words);
    table->height = height;
    table->words = words;
    return CONS32_DEVICE_OK;
}

/* Scan once per list and viewport height, even when a submit needs several load frames.
 * A matrix move selects the wide form even if a later move also changes BG1_SCROLL. */
static void measure(uint32_t height)
{
    list->height = height;
    memset(list->widths, 0, sizeof(list->widths));
    for (uint32_t i = 0; i < list->count; i++) {
        uint32_t code = list->moves[2u * i];
        uint32_t target = MOVE_TARGET(code);
        if (MOVE_ROW(code) >= height) {
            break;
        }
        if (target >= CONS32_COPPER_BG1_PA) {
            list->widths[2] = 8;
        } else if (list->widths[target] == 0) {
            list->widths[target] = 1;
        }
    }
}

Cons32DeviceStatus gfx2_rowtabs(const Gfx2Scene *scene)
{
    uint32_t height = scene->size >> 16;

    if (list == NULL) {
        return CONS32_DEVICE_OK;
    }
    if (height != list->height) {
        measure(height);
    }
    for (uint32_t i = 0; i < 3u; i++) {
        if (list->widths[i] == 0 || (i != 0 && (scene->layer[i - 1u][1] & 1u) == 0)) {
            tables[i].words = 0;
            continue;
        }
        const uint32_t *initial = i == 0 ? &scene->backdrop : scene->layer[i - 1u];
        Cons32DeviceStatus status = expand(i, height, list->widths[i], initial);
        if (status != CONS32_DEVICE_OK) {
            return status;
        }
    }
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
