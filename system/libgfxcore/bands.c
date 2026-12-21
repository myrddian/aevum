/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "pixel.h"
#include "storage.h"

static struct {
    uint32_t width, height, rows, count;
    bool active;
} band;

bool gc_in_bands(void)
{
    return band.active;
}

void gc_pp_finish(void)
{
    band.active = false;
}

bool gc_replay(const uint32_t *words, uint32_t count, uint32_t cost, uint32_t bytes)
{
    return gc_charge(band.count, cost * band.count, bytes * band.count) && gc_words(words, count);
}

/* The CP charges an empty dispatch in each band outside the draw. Round the
 * pixel term at each band boundary, including a short first or last band. */
static uint32_t dispatch_cost(uint32_t cycles, bool table, CoreRect area)
{
    uint32_t cost = 4 * band.count;
    if (area.w && area.h) {
        uint32_t x = (uint32_t)area.x;
        uint32_t groups = (x + area.w + 3) / 4 - x / 4;
        uint32_t y = (uint32_t)area.y;
        uint32_t end = y + area.h;
        /* A clipped dispatch has at most 1024 groups per row.
         * The common small draw cannot overflow the pixel budget.
         * Only divide to test the remaining draws. */
        uint32_t pixels = groups * area.h;
        if ((pixels > 1000000u || cycles > 64u) && cycles > 64000000u / pixels) {
            return 16000001u;
        }
        uint32_t line = cycles * groups;
        cost += area.h * (table ? 3u : 2u);
        if (!(line & 3u) || end <= band.rows) {
            return cost + (line * area.h + 3u) / 4u;
        }
        /* Round the partial bands separately from identical whole bands. */
        uint32_t next = y ? (y / band.rows + 1) * band.rows : band.rows;
        if (end <= next) {
            return cost + (line * area.h + 3u) / 4u;
        }
        uint32_t whole = (end - next) / band.rows;
        uint32_t tail = end - next - whole * band.rows;
        cost += (line * (next - y) + 3u) / 4u;
        cost += whole * ((line * band.rows + 3u) / 4u);
        cost += (line * tail + 3u) / 4u;
    }
    return cost;
}

static CoreRect full(void)
{
    CoreRect rect = {0, 0, band.width, band.height};
    return rect;
}

static bool rectangle(CoreRect area, uint32_t cycles, bool table)
{
    uint32_t words[3] = {0x20020000u, ((uint32_t)area.y << 16) | area.x,
                         ((uint32_t)area.h << 16) | area.w};
    return gc_charge(band.count, dispatch_cost(cycles, table, area), 0) && gc_words(words, 3);
}

static bool clear(uint32_t color)
{
    uint32_t code[4] = {0, 0x4c080000u | color, 0, 0x5c000000u};
    uint32_t slot = gc_slot(code, 4);
    uint32_t select = 0x11000100u | slot;
    return slot && gc_replay(&select, 1, 1, 0) && rectangle(full(), 2, false);
}

static Cons32DeviceStatus begin(CoreFrame *frame, CoreView target, uint32_t color, bool opaque,
                                uint32_t format)
{
    CoreSurface dst;
    uint32_t bytes = format ? 1u << (format - 1) : 1;
    if (!gc_frame(frame) || band.active || color > 255 || !gc_view(target, &dst) ||
        dst.space != CORE_VRAM || dst.bpp != 8 || dst.width > 1024 * bytes ||
        dst.role > CORE_SCENE_BACK || (format && (dst.role || dst.width % bytes ||
        ((dst.offset | dst.stride) & 3u))) ||
        (dst.flags & CORE_READ_ONLY)) {
        return CONS32_DEVICE_INVALID;
    }
    GcMark mark;
    gc_mark(&mark);
    band.width = dst.width / bytes;
    band.height = dst.height;
    uint32_t rows = gc_output() / ((dst.width + 3) & ~3u);
    band.rows = rows > 1024 ? 1024 : rows;
    band.count = (dst.height + band.rows - 1) / band.rows;
    uint32_t slot = gc_surface(target, 1);
    uint32_t words[2] = {0x22010000u | (format << 5) | slot, band.rows};
    band.active = true;
    /* Reserve the closing ENDB and all stores before adding a single draw. */
    if (!slot ||
        !gc_charge(1 + band.count, 33 * band.count + 8 * dst.height, dst.width * dst.height) ||
        !gc_words(words, 2) || (!opaque && !clear(color))) {
        gc_pp_finish();
        gc_rollback(&mark);
        return CONS32_DEVICE_NO_SPACE;
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_begin_bands(CoreFrame *frame, CoreView target, uint32_t backdrop)
{
    return begin(frame, target, backdrop, false, 0);
}

Cons32DeviceStatus gc_begin_opaque(CoreFrame *frame, CoreView target)
{
    return begin(frame, target, 0, true, 0);
}

Cons32DeviceStatus core_end_bands(CoreFrame *frame)
{
    uint32_t end = 0x23000000u;
    if (!gc_frame(frame) || !band.active) {
        return CONS32_DEVICE_INVALID;
    }
    band.active = false;
    if (!gc_words(&end, 1)) {
        band.active = true;
        return CONS32_DEVICE_NO_SPACE;
    }
    return CONS32_DEVICE_OK;
}

/* Clip without adding a possibly unrepresentable endpoint. */
static int32_t clip(int32_t *start, int32_t size, int32_t limit)
{
    if (*start >= limit || *start <= -size) {
        return 0;
    }
    if (*start < 0) {
        size += *start;
        *start = 0;
    }
    return size > limit - *start ? limit - *start : size;
}

/* An override applies to this dispatch only, including on the final band. */
static bool finish_rows(const GcBinding *b)
{
    static const uint32_t disable[2] = {0x14010000u, 0};
    return !b->rows || gc_replay(disable, 2, 2, 0);
}

static Cons32DeviceStatus draw(CoreFrame *frame, CoreBinding id, GcSceneInputs *inputs,
                               CoreRect area)
{
    GcBinding *b = gc_binding(id);
    if (!gc_frame(frame) || !band.active || area.w < 0 || area.h < 0 ||
        !gc_ready(b, inputs) || b->program->numerical) {
        return CONS32_DEVICE_INVALID;
    }
    area.w = clip(&area.x, area.w, band.width);
    area.h = clip(&area.y, area.h, band.height);
    if (!area.w || !area.h) {
        return CONS32_DEVICE_OK;
    }
    GcMark mark;
    gc_mark(&mark);
    uint32_t cycles = b->program->expanded * b->program->charge;
    if (!gc_emit_state(b, inputs, false) || !rectangle(area, cycles, b->rows != 0) ||
        !finish_rows(b)) {
        gc_rollback(&mark);
        return CONS32_DEVICE_NO_SPACE;
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_compute(CoreFrame *frame, CoreView target, CoreBinding id, uint32_t bits)
{
    GcBinding *b = gc_binding(id);
    uint32_t format = bits == 8 ? 1 : bits == 16 ? 2 : bits == 32 ? 3 : 0;
    if (!format || !gc_ready(b, NULL) || !b->program->numerical ||
        !gc_disjoint(b, target)) {
        return CONS32_DEVICE_INVALID;
    }
    GcMark mark;
    gc_mark(&mark);
    Cons32DeviceStatus status = begin(frame, target, 0, true, format);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    uint32_t cycles = b->program->expanded * b->program->charge;
    uint32_t fence = 0x40000000u;
    if (!gc_clear_aliases(b, target) || !gc_emit_state(b, NULL, false) ||
        !rectangle(full(), cycles, b->rows != 0) ||
        !finish_rows(b) || core_end_bands(frame) || !gc_charge(1, 1, 0) || !gc_words(&fence, 1)) {
        gc_pp_finish();
        gc_rollback(&mark);
        return CONS32_DEVICE_NO_SPACE;
    }
    gc_state.draft.compute_words += gc_state.draft.words - mark.words;
    gc_state.draft.result_bytes = band.width * band.height * (bits / 8);
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_draw(CoreFrame *frame, CoreBinding id, CoreRect area)
{
    return draw(frame, id, NULL, area);
}

Cons32DeviceStatus gc_layer(CoreFrame *frame, CoreBinding binding, GcSceneInputs *inputs)
{
    return draw(frame, binding, inputs, full());
}

static uint32_t sprite_cost(const uint32_t *record, uint32_t cycles, bool rows)
{
    CoreRect rect = {0};
    if (record[3] & 1u) {
        rect.x = (int16_t)record[0];
        rect.y = (int16_t)(record[0] >> 16);
        rect.w = clip(&rect.x, 8 * (1 + ((record[2] >> 16) & 63)), band.width);
        rect.h = clip(&rect.y, 8 * (1 + ((record[2] >> 24) & 63)), band.height);
    }
    return dispatch_cost(cycles, rows, rect);
}

/* With a fixed Y and width divisible by eight, only two group counts are
 * possible before clipping. Compute each with the normal per-band rounding. */
static uint32_t motion_cost(GcMotion *m, const uint32_t *record)
{
    uint32_t xy = record[0];
    uint32_t width = 8 * (1 + ((record[2] >> 16) & 63));
    if (!(record[3] & 1u) || width > band.width) {
        return sprite_cost(record, 2, false);
    }
    if ((xy & 0xffffu) > band.width - width) {
        return sprite_cost(record, 2, false);
    }
    m->y = xy & 0xffff0000u;
    m->range = band.width - width + 1;
    CoreRect rect = {0, (int16_t)(xy >> 16), width, 0};
    rect.h = clip(&rect.y, 8 * (1 + ((record[2] >> 24) & 63)), band.height);
    m->aligned = dispatch_cost(2, false, rect);
    rect.x = 1;
    m->shifted = dispatch_cost(2, false, rect);
    return xy & 3u ? m->shifted : m->aligned;
}

/* Costs describe current CPU records, even if the application later discards
 * this draft. Reprocessing a dirty index subtracts the last computed cost. */
static bool charge_sprites(GcSpriteBatch *batch, uint32_t cycles, bool table, bool replay)
{
    bool rebuild = batch->width != band.width || batch->height != band.height ||
                   batch->rows != band.rows || batch->cycles != cycles || batch->table != table;
    if (rebuild) {
        batch->width = band.width;
        batch->height = band.height;
        batch->rows = band.rows;
        batch->cycles = cycles;
        batch->table = table;
        batch->total = 0;
    }
    uint32_t count = rebuild ? batch->count : batch->changed;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t slot = rebuild ? i : (batch->run ? batch->run - 1 + i : batch->dirty[i]);
        if (!rebuild) {
            batch->total -= batch->motion[slot].cost;
        }
        if (rebuild) {
            batch->motion[slot].range = 0;
        }
        const uint32_t *record = batch->records + 4 * slot;
        uint32_t cost;
        GcMotion *m = &batch->motion[slot];
        if (!replay) {
            cost = sprite_cost(record, cycles, table);
        } else if (record[0] - m->y < m->range) {
            cost = record[0] & 3u ? m->shifted : m->aligned;
        } else {
            cost = motion_cost(m, record);
        }
        batch->motion[slot].cost = cost;
        batch->total += cost;
    }
    return gc_charge(replay ? 0 : band.count * batch->count, batch->total, 0);
}

/* A direct replay can follow a discarded draft with a different last band. */
uint32_t gc_motion_cost(GcSpriteBatch *batch, uint32_t index)
{
    band.width = batch->width;
    band.height = batch->height;
    band.rows = batch->rows;
    band.count = (band.height + band.rows - 1) / band.rows;
    return motion_cost(&batch->motion[index], batch->records + 4 * index);
}

Cons32DeviceStatus gc_recharge(GcSpriteBatch *batch, uint32_t width, uint32_t height, uint32_t rows)
{
    band.width = width;
    band.height = height;
    band.rows = rows;
    band.count = (height + rows - 1) / rows;
    return charge_sprites(batch, 2, false, true) ? CONS32_DEVICE_OK : CONS32_DEVICE_NO_SPACE;
}

Cons32DeviceStatus gc_sprites(CoreFrame *frame, CoreBinding id, GcSceneInputs *inputs,
                              GcSpriteBatch *batch)
{
    GcBinding *b = gc_binding(id);
    if (!gc_frame(frame) || !band.active || !gc_ready(b, inputs) || b->program->numerical) {
        return CONS32_DEVICE_INVALID;
    }
    GcMark mark;
    gc_mark(&mark);
    uint32_t cycles = b->program->expanded * b->program->charge;
    if (!gc_emit_state(b, inputs, true) || !charge_sprites(batch, cycles, b->rows != 0, false) ||
        gc_reserve_sprites(batch) != CONS32_DEVICE_OK || !finish_rows(b)) {
        gc_rollback(&mark);
        return CONS32_DEVICE_NO_SPACE;
    }
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
