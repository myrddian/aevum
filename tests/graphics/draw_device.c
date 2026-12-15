/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../../system/libgfxcore/storage.h"
#include "../../system/libgfxcore/transfer.h"
#include "gfx2_draw_test.h"

#include <cons32_draw.h>

/* Capture guest transfers in the component suite's DrawSet. Surface ids identify
 * VRAM or input TRAM. The C17 device runs the actual recorded words. */
static const CoreSurface views[] = {
    {0},
    {0, 16, 8, 17, 8, CORE_VRAM, 0, 0},
    {144, 16, 2, 3, 1, CORE_VRAM, 0, 0},
    {1, 15, 8, 17, 8, CORE_VRAM, 0, 0},
    {0, 16, 8, 16, 8, CORE_INPUT, 0, 0},
    {256, 16, 8, 16, 8, CORE_VRAM, 0, 0},
};
GcState gc_state;
static CoreFrame frame;
static GcMark draft;
static DrawSet set;

bool gc_frame(CoreFrame *f)
{
    return f == &frame;
}

bool gc_in_bands(void)
{
    return false;
}

bool gc_view(CoreView id, CoreSurface *s)
{
    assert(id >= 1 && id < sizeof views / sizeof views[0]);
    *s = views[id];
    return true;
}

CoreResource gc_resource(CoreView id)
{
    (void)id;
    return 1;
}

uint32_t gc_surface(CoreView id, uint32_t write)
{
    const CoreSurface *s = &views[id];
    assert(!write || id != 2);
    if (s->space == CORE_INPUT) {
        draw_set_surface(&set, id, s->offset, SIZE(s->width, s->height), s->stride, 0x80000013);
        return id;
    }
    draw_set_surface(&set, id, TARGET_BASE + s->offset, SIZE(s->width, s->height), s->stride,
                     s->bpp == 8 ? SURFACE_VRAM : 0x80000000);
    return id;
}

void gc_mark(GcMark *m)
{
    *m = draft;
}

void gc_rollback(const GcMark *m)
{
    draft = *m;
}

bool gc_charge(uint32_t commands, uint32_t edges, uint32_t bytes)
{
    assert(commands == 1);
    draft.edges += edges;
    draft.bytes += bytes;
    return true;
}

uint32_t gc_slot(const uint32_t *words, uint32_t count)
{
    assert(count <= 16 && draft.slots < 224);
    uint32_t id = 32 + draft.slots++;
    memcpy(set.slot[id], words, 4 * count);
    return id;
}

bool gc_words(const uint32_t *words, uint32_t count)
{
    assert(count == 1 && draft.words + 1 < DRAW_LIST_WORDS);
    set.list[draft.words++] = words[0];
    return true;
}

static void execute(uint8_t *state)
{
    set.words = draft.words + 1;
    draw_set_put(&set, state);
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    assert(gfx2_reg(state, FRAME_COST) == 4161 + draft.edges + (draft.bytes + 7) / 8);
    memset(&draft, 0, sizeof draft);
    memset(&set, 0, sizeof set);
}

static void rectangles(void)
{
    uint8_t *state = gfx2_machine();
    uint8_t *image = gfx2_vram(state) + TARGET_BASE;
    memset(image, 0x5a, 136);
    image[144] = 0x81;
    image[147] = 0x42;
    for (int32_t i = 0; i < 16; i++) {
        image[6 * 17 + i] = (uint8_t)i;
        image[7 * 17 + i] = (uint8_t)i;
    }
    for (int32_t i = 0; i < 4; i++) {
        CoreRect pixel = {i, 0, 1, 1};
        assert(draw_fill(&frame, 1, pixel, 0x3c, (uint32_t)i) == 0);
    }
    CoreRect strip = {0, 0, 8, 2};
    CoreInk ink = {9, 2, 1, 0};
    assert(draw_expand(&frame, 1, 0, 1, 2, strip, ink) == 0);
    ink.opaque = 0;
    strip.x = 1;
    assert(draw_expand(&frame, 1, -2, 3, 2, strip, ink) == 0);
    CoreRect row = {0, 6, 15, 1};
    assert(draw_copy(&frame, 3, 0, 6, 1, row, 0) == 0);
    row.y++;
    assert(draw_key(&frame, 1, 0, 7, 3, row, 5, 0) == 0);
    execute(state);
    const uint8_t modes[] = {0x3c, 0x66, 0x18, 0x7e};
    const uint8_t opaque[] = {9, 2, 2, 2, 2, 2, 2, 9};
    assert(memcmp(image, modes, 4) == 0);
    assert(memcmp(image + 17, opaque, 8) == 0);
    assert(image[3 * 17 + 4] == 9 && image[3 * 17] == 0x5a);
    assert(image[4 * 17 + 3] == 9 && image[4 * 17 + 4] == 0x5a);
    for (int32_t i = 0; i < 15; i++) {
        assert(image[6 * 17 + 1 + i] == i);
        assert(image[7 * 17 + i] == (i == 4 ? 4 : i + 1));
    }
    for (int32_t y = 0; y < 8; y++) {
        assert(image[y * 17 + 16] == 0x5a);
    }
    gfx2_free(state);
}

static void lines(void)
{
    uint8_t *state = gfx2_machine();
    uint8_t *image = gfx2_vram(state) + TARGET_BASE;
    memset(image, 0, 136);
    for (int32_t x = -4; x <= 20; x += 6) {
        for (int32_t y = -8; y <= 16; y += 6) {
            assert(draw_line(&frame, 1, 8, 4, x, y, 7, 1) == 0);
            assert(draw_line(&frame, 1, x, y, 8, 4, 7, 1) == 0);
        }
    }
    assert(draw_line(&frame, 1, -32768, -32768, 32767, 32767, 7, 0) == 0);
    assert(draw_line(&frame, 1, -1, 2, 3, 4, 9, 0) == 0);
    assert(draw_line(&frame, 1, 15, 7, 15, 7, 2, 0) == 0);
    execute(state);
    for (int32_t i = 0; i < 136; i++) {
        int32_t x = i % 17;
        int32_t y = i / 17;
        int32_t value = x == y ? 7 : 0;
        if (x <= 3 && y == 3 + x / 2) {
            value = 9;
        }
        assert(image[i] == (x == 15 && y == 7 ? 2 : value));
    }
    gfx2_free(state);
}

static void scratch(void)
{
    gc_state.compact = true;
    assert(core_load(&frame, 4, 1) == CONS32_DEVICE_OK);
    assert(draft.words == 1 && set.list[0] == 0x30000020);
    GcMark before = draft;
    DrawSet saved = set;
    assert(core_store(&frame, 4, 5) == CONS32_DEVICE_INVALID);
    assert(core_store(&frame, 5, 4) == CONS32_DEVICE_FAULT_UNAVAILABLE);
    assert(memcmp(&before, &draft, sizeof draft) == 0);
    assert(memcmp(&saved, &set, sizeof set) == 0);

    gc_state.compact = false;
    assert(core_store(&frame, 5, 4) == CONS32_DEVICE_OK);
    assert(draft.words == 2 && set.list[1] == 0x31000021);
    uint8_t *state = gfx2_machine();
    uint8_t *image = gfx2_vram(state) + TARGET_BASE;
    for (uint32_t i = 0; i < 136; i++) {
        image[i] = (uint8_t)i;
    }
    execute(state);
    for (uint32_t y = 0; y < 8; y++) {
        assert(memcmp(image + y * 17, image + 256 + y * 16, 16) == 0);
    }
    gfx2_free(state);
}

int main(void)
{
    scratch();
    rectangles();
    lines();
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
