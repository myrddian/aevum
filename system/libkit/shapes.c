/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#include "../drawlist/drawlist.h"

/* Lines, shapes and surfaces. Each is one draw command: recorded into the canvas's list or, on a canvas
 * of pixels, run at once by the draw list library, so both draw the same. */

#define SHAPE_WORDS 8

static void draw(KitCanvas *canvas, const DlList *one)
{
    KitRect c = kit_visible(canvas, canvas->clip);
    uint32_t words[5 + SHAPE_WORDS];
    DlList list = {words, 5 + SHAPE_WORDS, 0};
    int32_t bounds[4];

    if (!c.w || !c.h || !one->count) {
        return;
    }
    if (canvas->list) {
        kit_record_command(canvas, one->words, one->count);
        return;
    }
    DlTarget target = {canvas->pixels, canvas->stride, canvas->height, 0, 0, 0, 0, 0, 0};
    dl_clip(&list, c.x, c.y, c.w, c.h);
    for (int32_t i = 0; i < one->count; i++) {
        words[list.count++] = one->words[i];
    }
    dl_run(&target, words, list.count, bounds);
}

static uint8_t color_of(const KitCanvas *canvas, uint8_t role)
{
    return canvas->theme->role[role % KIT_ROLES];
}

void kit_line(KitCanvas *canvas, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t role)
{
    uint32_t words[SHAPE_WORDS];
    DlList one = {words, SHAPE_WORDS, 0};
    dl_line(&one, x0, y0, x1, y1, color_of(canvas, role));
    draw(canvas, &one);
}

void kit_shape(KitCanvas *canvas, KitShape shape, KitRect area, uint8_t role)
{
    static const uint8_t ops[KIT_SHAPES] = {DL_FRAME, DL_ELLIPSE, DL_DISC};
    uint32_t words[SHAPE_WORDS];
    DlList one = {words, SHAPE_WORDS, 0};
    if ((uint32_t)shape < KIT_SHAPES && area.w > 0 && area.h > 0) {
        dl_shape(&one, ops[shape], area.x, area.y, area.w, area.h, color_of(canvas, role));
        draw(canvas, &one);
    }
}

void kit_triangle(KitCanvas *canvas, const int32_t points[6], uint8_t role)
{
    uint32_t words[SHAPE_WORDS];
    DlList one = {words, SHAPE_WORDS, 0};
    dl_triangle(&one, points, color_of(canvas, role));
    draw(canvas, &one);
}

bool kit_surface(KitCanvas *canvas, int32_t surface, KitRect source, int32_t x, int32_t y, int32_t key)
{
    if (!canvas->list || surface <= 0) {
        return false;
    }
    KitRect seen = kit_visible(canvas, (KitRect){x, y, source.w, source.h});
    if (seen.w && seen.h) {
        KitRect part = {source.x + seen.x - x, source.y + seen.y - y, seen.w, seen.h};
        kit_record_surface(canvas, surface, part, seen.x, seen.y, key);
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
