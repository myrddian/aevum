/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "../libgfxcore/transfer.h"
#include "internal.h"

#include <string.h>

/* All frozen runs of one font use the same copy. A refused submit keeps
 * these hooks live. Only the last acceptance changes the selected copy. */
static void finished(uint32_t id, CoreFence fence)
{
    Run *run = text_find_run(id);
    Font *font = run->font;
    if (fence) {
        run->installed[font->copy] = run->revision;
        run->last = fence;
    }
    run->mask = 0;
    run->frozen = false;
    font->frozen--;
    if (!font->frozen && fence) {
        font->copy ^= 1u;
    }
}

static void rasterize(Run *run)
{
    for (uint32_t y = 0; y < TEXT_HEIGHT; y++) {
        uint8_t *row = run->pixels + y * run->width;
        for (uint32_t x = 0; x < run->count; x++) {
            row[x] = run->font->rows[TEXT_HEIGHT * run->glyphs[x] + y];
        }
        memset(row + run->count, 0, run->width - run->count);
    }
}

/* Reserve the callback and any upload inside the caller's checkpoint.
 * Changing the freeze count is the last step after the transfer or borrow. */
static bool stage(Run *run)
{
    if (run->frozen) {
        return true;
    }
    if (!gc_hook(finished, run->id)) {
        return false;
    }
    Font *font = run->font;
    if (run->installed[font->copy] == run->revision) {
        return true;
    }
    if (!run->installed[0] && !run->installed[1]) {
        rasterize(run);
    }
    uint32_t offset = run->line * TEXT_LINE_BYTES + run->column;
    return gc_defer_upload(font->resource[font->copy], offset, run->pixels, run->width, TEXT_HEIGHT,
                           TEXT_COLUMNS);
}

static void freeze(Run *run)
{
    if (!run->frozen) {
        run->frozen = true;
        run->font->frozen++;
    }
}

static CoreRect place(const Run *run)
{
    CoreRect area = {run->column * 8u, run->line * TEXT_HEIGHT, run->count * 8u, TEXT_HEIGHT};
    return area;
}

Cons32DeviceStatus text_mask(CoreFrame *frame, TextRun id, TextMask *out)
{
    Run *run = text_find_run(id);
    if (!run || !gc_frame(frame) || gc_in_bands() || !gc_buffer(out, sizeof(*out))) {
        return CONS32_DEVICE_INVALID;
    }
    Font *font = run->font;
    if (run->count && !run->mask) {
        Cons32DeviceStatus status = text_resident(font);
        if (status != CONS32_DEVICE_OK) {
            return status;
        }
        GcMark mark;
        gc_mark(&mark);
        if (!stage(run)) {
            gc_rollback(&mark);
            return CONS32_DEVICE_NO_SPACE;
        }
        run->mask = gc_borrow(font->view[font->copy], place(run));
        if (!run->mask) {
            gc_rollback(&mark);
            return CONS32_DEVICE_NO_SPACE;
        }
        freeze(run);
    }
    TextMask mask = {run->mask, {0, 0, run->count * 8u, TEXT_HEIGHT}, run->revision};
    *out = mask;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus text_draw(CoreFrame *frame, CoreView dst, TextRun id, int32_t x, int32_t y,
                             CoreInk ink)
{
    Run *run = text_find_run(id);
    CoreSurface target;
    if (!run || !gc_frame(frame) || gc_in_bands() || !gc_view(dst, &target) ||
        target.space != CORE_VRAM || target.bpp != 8 || (target.flags & CORE_READ_ONLY) ||
        target.role > CORE_SCENE_BACK || x < -32768 || x > 32767 || y < -32768 || y > 32767 ||
        ink.fg > 255 || ink.bg > 255 || ink.opaque > 1 || ink.logic > 3) {
        return CONS32_DEVICE_INVALID;
    }
    CoreRect area = place(run);
    if (!area.w || x + area.w <= 0 || y + area.h <= 0 || x >= (int32_t)target.width ||
        y >= (int32_t)target.height) {
        return CONS32_DEVICE_OK;
    }
    Font *font = run->font;
    Cons32DeviceStatus status = text_resident(font);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    GcMark mark;
    gc_mark(&mark);
    if (!stage(run)) {
        gc_rollback(&mark);
        return CONS32_DEVICE_NO_SPACE;
    }
    status = gc_expand(frame, dst, x, y, font->view[font->copy], area, ink);
    if (status != CONS32_DEVICE_OK) {
        gc_rollback(&mark);
        return status;
    }
    freeze(run);
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
