/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "v2_hold.h"

#include <cons32_gfx2.h>
#include <string.h>

/* The tile and map stores (spec/abi/libgfx-v3-frames.md#vram-map, #uploads): what V1 keeps in
 * tile RAM and the two maps, at the same offsets, in VRAM. An upload is a word-aligned range of
 * whole words, which tiles are. A map entry is half a word: one that an upload starts or ends
 * on, at an odd place, goes to scene staging, since the driver cannot read its neighbour back,
 * and a COPY at the head of the next scene part places its two bytes. */

#define V1_TILE_RAM 0xF0200000u
#define V1_MAPS 0xF0240000u
#define STAGED 16u /* entries that wait in the first 64 bytes of scene staging */
#define WORD3_STORE 0x80000003u /* VRAM bytes */
#define STORE_ROWS 256u /* the map store and scene staging: 65,536 bytes each */

/* The VRAM address of each staged entry, 0 for a free place: entry i is the word at 4 i. */
static uint32_t staged[STAGED];
static uint32_t values[STAGED]; /* the words at those places, for a joint upload */

void gfx2_stores_reset(void)
{
    memset(staged, 0, sizeof(staged));
}

void gfx2_stores_placed(void)
{
    gfx2_stores_reset();
}

uint32_t gfx2_stores_staged(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < STAGED; i++) {
        count += staged[i] != 0 ? 1u : 0u;
    }
    return count;
}

/* The COPYs of the staged entries, two bytes each from scene staging to the map store. */
void gfx2_stores_head(Gfx2Part *part)
{
    for (uint32_t i = 0; i < STAGED; i++) {
        uint32_t to = staged[i] - GFX2_MAP_STORE;
        if (staged[i] == 0) {
            continue;
        }
        gfx2_scene_surface(part, GFX2_SCENE_MAP_STORE, GFX2_MAP_STORE,
                           GFX2_EXTENT_ROW | STORE_ROWS << 16, GFX2_EXTENT_ROW, WORD3_STORE);
        gfx2_scene_surface(part, GFX2_SCENE_STAGE, GFX2_SCENE_STAGING,
                           GFX2_EXTENT_ROW | STORE_ROWS << 16, GFX2_EXTENT_ROW, WORD3_STORE);
        Gfx2Transfer copy = {GFX2_OP_COPY, GFX2_SCENE_STAGE, GFX2_SCENE_MAP_STORE, 4u * i,
                             CONS32_PACK_XY(to % GFX2_EXTENT_ROW, to / GFX2_EXTENT_ROW),
                             CONS32_PACK_XY(2, 1), 0, 0, 0};
        gfx2_part_transfer(part, &copy);
    }
}

/* The place of an entry: that of an earlier value for the same address, or else a free one.
 * STAGED when there is none. */
static uint32_t place_of(uint32_t vram)
{
    uint32_t place = STAGED;

    for (uint32_t i = 0; i < STAGED; i++) {
        if (staged[i] == vram) {
            return i;
        }
        if (staged[i] == 0 && place == STAGED) {
            place = i;
        }
    }
    return place;
}

static uint32_t map_word(const uint8_t *entry)
{
    return (uint32_t)entry[0] | (uint32_t)entry[1] << 8;
}

/* Upload both ends in one window, preserving the intervening words. A refused OPEN cannot
 * replace the old head while leaving the tail unstaged. A single entry still costs one word. */
static Cons32DeviceStatus stage(uint32_t head, const uint8_t *bytes, uint32_t tail)
{
    uint32_t a = place_of(head);
    if (a == STAGED) {
        return CONS32_DEVICE_IO;
    }
    uint32_t old = staged[a];
    staged[a] = head;
    uint32_t b = tail == 0 ? a : place_of(tail);
    if (b == STAGED) {
        staged[a] = old;
        return CONS32_DEVICE_IO;
    }
    uint32_t first = a < b ? a : b, last = a > b ? a : b;
    uint32_t before_a = values[a], before_b = values[b];
    values[a] = map_word(bytes);
    if (tail != 0) {
        values[b] = map_word(bytes + (tail - head));
    }
    Cons32DeviceStatus status = gfx2_upload(GFX2_SCENE_STAGING + 4u * first,
                                            (const uint8_t *)&values[first],
                                            4u * (last - first + 1u), NULL);
    if (status != CONS32_DEVICE_OK) {
        staged[a] = old;
        values[a] = before_a;
        values[b] = before_b;
    } else {
        gfx2_hold_map(head, values[a]);
        if (tail != 0) {
            staged[b] = tail;
            gfx2_hold_map(tail, values[b]);
        }
    }
    return status;
}

/* Whether an earlier value of an entry waits, so that a new one takes its place. */
static bool waits(uint32_t vram)
{
    return place_of(vram) != STAGED && staged[place_of(vram)] == vram;
}

/* Makes sure of a place for each odd entry of an upload, `head` and `tail`, 0 for none, before
 * either is staged. With too few, a frame that only places the staged entries is committed and
 * waited for, which a caller with interrupts off cannot do: it is busy with that frame
 * committed, and the frame carries no entry of the call's own. */
static Cons32DeviceStatus places(uint32_t head, uint32_t tail)
{
    uint32_t wanted = 0, vacant = STAGED - gfx2_stores_staged();

    wanted += head != 0 && !waits(head) ? 1u : 0u;
    wanted += tail != 0 && !waits(tail) ? 1u : 0u;
    return wanted > vacant ? gfx2_scene_place() : CONS32_DEVICE_OK;
}

/* A map upload: the whole words go to the store first, and then an odd first or last entry to
 * staging. A staged entry that the whole words cover is older than they are, and is dropped.
 * The call stages nothing until it has a place for each of its odd entries, and a call that
 * fails after that keeps neither staged: with interrupts off a busy call leaves at most whole
 * words written, as any upload does. The length is not 0. */
static Cons32DeviceStatus map_upload(uint32_t vram, const uint8_t *bytes, uint32_t length)
{
    Cons32DeviceStatus status = CONS32_DEVICE_OK;
    uint32_t first = vram + (vram & 2u);
    uint32_t end = vram + length;
    uint32_t last = end - ((end - first) & 2u);

    if (last != first) {
        status = gfx2_upload(first, bytes + (first - vram), last - first, NULL);
    }
    for (uint32_t i = 0; status == CONS32_DEVICE_OK && i < STAGED; i++) {
        if (staged[i] >= first && staged[i] < last) {
            staged[i] = 0;
        }
    }
    if (status == CONS32_DEVICE_OK) {
        status = places(first != vram ? vram : 0, last != end ? last : 0);
    }
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (first != vram) {
        return stage(vram, bytes, last != end ? last : 0);
    }
    return last != end ? stage(last, bytes + (last - vram), 0) : CONS32_DEVICE_OK;
}

/* What the scene loaded from the range is stale from here on, also after a failure part-way,
 * which leaves the earlier chunks written. */
Cons32DeviceStatus gfx2_store_upload(uint32_t address, const uint8_t *bytes, uint32_t length)
{
    bool map = address >= V1_MAPS;
    uint32_t vram = map ? GFX2_MAP_STORE + (address - V1_MAPS)
                        : GFX2_TILE_STORE + (address - V1_TILE_RAM);

    /* An empty upload is done, as under V1: a map's has no entry to send or to stage. */
    if (length == 0) {
        return CONS32_DEVICE_OK;
    }
    if (!gfx2_route_current()) {
        return CONS32_DEVICE_CONFLICT;
    }
    gfx2_reclaim_scene();
    Cons32DeviceStatus status = map ? map_upload(vram, bytes, length)
                                    : gfx2_upload(vram, bytes, length, NULL);

    gfx2_residency_touch(vram, length);
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
