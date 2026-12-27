/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "drawlist_internal.h"

/* The software executor. dl_run validates the whole list, then draws it. */

typedef struct {
    int32_t x0, y0, x1, y1;
} Box;

typedef struct {
    const DlTarget *t;
    Box clip;
    Box touched;
    uint8_t fg[DL_STYLES], bg[DL_STYLES];
    bool smooth[DL_STYLES];
} Run;

/* The list may be in memory its client can still write, so each word is read once, through this. */
static uint32_t load(const uint32_t *p)
{
    return *(const volatile uint32_t *)p;
}

static Box meet(Box a, Box b)
{
    Box r = {a.x0 > b.x0 ? a.x0 : b.x0, a.y0 > b.y0 ? a.y0 : b.y0, a.x1 < b.x1 ? a.x1 : b.x1,
             a.y1 < b.y1 ? a.y1 : b.y1};
    if (r.x1 < r.x0) {
        r.x1 = r.x0;
    }
    if (r.y1 < r.y0) {
        r.y1 = r.y0;
    }
    return r;
}

static bool empty(Box b)
{
    return b.x1 <= b.x0 || b.y1 <= b.y0;
}

static Box box_of(const uint32_t *c)
{
    int32_t x = (int32_t)c[1], y = (int32_t)c[2];
    return (Box){x, y, x + (int32_t)c[3], y + (int32_t)c[4]};
}

/* The part of b that is drawn: inside the clip, which is inside the target. It joins the bounds. */
static Box visible(Run *r, Box b)
{
    Box v = meet(b, r->clip);
    if (empty(v)) {
        return v;
    }
    Box *u = &r->touched;
    if (empty(*u)) {
        *u = v;
    } else {
        u->x0 = v.x0 < u->x0 ? v.x0 : u->x0;
        u->y0 = v.y0 < u->y0 ? v.y0 : u->y0;
        u->x1 = v.x1 > u->x1 ? v.x1 : u->x1;
        u->y1 = v.y1 > u->y1 ? v.y1 : u->y1;
    }
    return v;
}

static void fill_box(Run *r, Box b, uint32_t color)
{
    Box v = visible(r, b);
    for (int32_t y = v.y0; y < v.y1; y++) {
        memset(r->t->pixels + y * r->t->stride + v.x0, (int)(color & 0xffu), (size_t)(v.x1 - v.x0));
    }
}

/* A glyph that crosses the clip: each pixel is tested, as kit_text's glyph does. */
static void glyph_clipped(Run *r, int32_t x, int32_t y, uint8_t ch, uint8_t fg, uint8_t bg)
{
    const volatile uint8_t *rows = r->t->font + (uint32_t)ch * DL_GLYPH_H;
    for (int32_t row = 0; row < DL_GLYPH_H; row++) {
        uint8_t bits = rows[row];
        for (int32_t col = 0; col < DL_GLYPH_W; col++) {
            int32_t px = x + col, py = y + row;
            if (px >= r->clip.x0 && px < r->clip.x1 && py >= r->clip.y0 && py < r->clip.y1) {
                r->t->pixels[py * r->t->stride + px] = (bits & (0x80u >> col)) ? fg : bg;
            }
        }
    }
}

/* A glyph wholly inside the clip: each row is written straight, as kit_text's glyph_whole does. */
static void glyph_whole(Run *r, int32_t x, int32_t y, uint8_t ch, uint8_t fg, uint8_t bg)
{
    const volatile uint8_t *rows = r->t->font + (uint32_t)ch * DL_GLYPH_H;
    uint8_t *line = r->t->pixels + y * r->t->stride + x;
    for (int32_t row = 0; row < DL_GLYPH_H; row++, line += r->t->stride) {
        uint32_t bits = rows[row];
        for (int32_t col = 0; col < DL_GLYPH_W; col++, bits <<= 1) {
            line[col] = (bits & 0x80u) ? fg : bg;
        }
    }
}

/* A smooth glyph, clipped per pixel: coverage of 8 or more is fg. */
static void glyph_smooth(Run *r, int32_t x, int32_t y, uint8_t ch, uint8_t fg, uint8_t bg)
{
    const volatile uint8_t *rows = r->t->smooth + (uint32_t)ch * 64;
    for (int32_t row = 0; row < DL_GLYPH_H; row++) {
        int32_t py = y + row;
        for (int32_t col = 0; col < DL_GLYPH_W; col++) {
            int32_t px = x + col;
            if (px >= r->clip.x0 && px < r->clip.x1 && py >= r->clip.y0 && py < r->clip.y1) {
                uint32_t pair = rows[row * 4 + col / 2];
                uint32_t cover = (col & 1) ? pair >> 4 : pair & 0xfu;
                r->t->pixels[py * r->t->stride + px] = cover >= 8 ? fg : bg;
            }
        }
    }
}

static void text(Run *r, const uint32_t *c, const uint32_t *list)
{
    int32_t x = (int32_t)c[1], y = (int32_t)c[2], count = (int32_t)c[3];
    for (int32_t i = 0; i < count; i++, x += DL_GLYPH_W) {
        uint32_t pair = load(list + 4 + i / 2) >> (16 * (i & 1));
        uint8_t ch = (uint8_t)pair, style = (uint8_t)(pair >> 8) & (DL_STYLES - 1);
        Box cell = {x, y, x + DL_GLYPH_W, y + DL_GLYPH_H};
        Box v = visible(r, cell);
        if (r->smooth[style] && r->t->smooth) {
            if (!empty(v)) {
                glyph_smooth(r, x, y, ch, r->fg[style], r->bg[style]);
            }
        } else if (v.x1 - v.x0 == DL_GLYPH_W && v.y1 - v.y0 == DL_GLYPH_H) {
            glyph_whole(r, x, y, ch, r->fg[style], r->bg[style]);
        } else if (!empty(v)) {
            glyph_clipped(r, x, y, ch, r->fg[style], r->bg[style]);
        }
    }
}

/* The destination is clipped; the source is read unclipped, so it is the destination moved back. */
static void copy(Run *r, const uint32_t *c)
{
    int32_t dx = (int32_t)c[5], dy = (int32_t)c[6];
    Box dest = {dx, dy, dx + (int32_t)c[3], dy + (int32_t)c[4]};
    Box v = visible(r, dest);
    int32_t stride = r->t->stride;
    int32_t from_x = (int32_t)c[1] + (v.x0 - dx), from_y = (int32_t)c[2] + (v.y0 - dy);
    int32_t rows = v.y1 - v.y0;
    for (int32_t i = 0; i < rows && v.x1 > v.x0; i++) {
        int32_t n = dy > (int32_t)c[2] ? rows - 1 - i : i;
        memmove(r->t->pixels + (v.y0 + n) * stride + v.x0, r->t->pixels + (from_y + n) * stride + from_x,
                (size_t)(v.x1 - v.x0));
    }
}

static void pixels(Run *r, const uint32_t *c, bool keyed)
{
    Box v = visible(r, box_of(c));
    int32_t stride = r->t->stride;
    for (int32_t y = v.y0; y < v.y1; y++) {
        uint8_t *to = r->t->pixels + y * stride;
        const uint8_t *from = r->t->page + y * stride;
        if (!keyed) {
            memcpy(to + v.x0, from + v.x0, (size_t)(v.x1 - v.x0));
            continue;
        }
        for (int32_t x = v.x0; x < v.x1; x++) {
            if (from[x] != (uint8_t)c[5]) {
                to[x] = from[x];
            }
        }
    }
}

/* A LINE, FRAME, ELLIPSE, DISC or TRIANGLE, as the rectangles it is made of. */
static void shape(Run *r, const uint32_t *c)
{
    const int32_t clip[4] = {r->clip.x0, r->clip.y0, r->clip.x1, r->clip.y1};
    uint32_t color = c[0] >> 16 == 8 ? c[7] : c[5];
    DlShape s;
    int32_t part[4];

    dl_shape_begin(&s, c, clip);
    while (dl_shape_next(&s, part)) {
        fill_box(r, (Box){part[0], part[1], part[0] + part[2], part[1] + part[3]}, color);
    }
}

static void surface(Run *r, const uint32_t *c)
{
    const DlSurface *from = dl_surface_find(r->t->surfaces, r->t->surface_count, r->t->owner, (int32_t)c[1]);
    int32_t part[4];

    if (!from || !dl_surface_part(from, c, part)) {
        return;
    }
    /* What moves a target pixel to its surface pixel. */
    int32_t left = (int32_t)c[2] - (int32_t)c[6], up = (int32_t)c[3] - (int32_t)c[7];
    Box v = visible(r, (Box){part[0], part[1], part[2], part[3]});
    for (int32_t y = v.y0; y < v.y1; y++) {
        uint8_t *to = r->t->pixels + y * r->t->stride;
        const uint8_t *row = from->pixels + (y + up) * from->stride + left;
        for (int32_t x = v.x0; x < v.x1; x++) {
            if (row[x] != c[8]) {
                to[x] = row[x];
            }
        }
    }
}

static void step(Run *r, const uint32_t *c, const uint32_t *list)
{
    switch (c[0] & 0xffffu) {
    case DL_CLIP:
        r->clip = meet(box_of(c), (Box){0, 0, r->t->stride, r->t->height});
        break;
    case DL_FILL:
        fill_box(r, box_of(c), c[5]);
        break;
    case DL_STYLE:
        r->fg[c[1] & (DL_STYLES - 1)] = (uint8_t)c[2];
        r->bg[c[1] & (DL_STYLES - 1)] = (uint8_t)c[3];
        r->smooth[c[1] & (DL_STYLES - 1)] = (c[1] & DL_STYLE_SMOOTH) != 0;
        break;
    case DL_TEXT:
        text(r, c, list);
        break;
    case DL_COPY:
        copy(r, c);
        break;
    case DL_PIXELS:
        pixels(r, c, false);
        break;
    case DL_KEYED:
        pixels(r, c, true);
        break;
    case DL_SURFACE:
        surface(r, c);
        break;
    default:
        shape(r, c);
        break;
    }
}

/* The drawing pass, which trusts nothing: each command's header is read once, its operands are copied
 * and checked as copied, and what is drawn stays inside the target whatever the list holds. */
void dl_draw(const DlTarget *t, const uint32_t *words, int32_t count, int32_t bounds[4])
{
    Run r;
    memset(&r, 0, sizeof r);
    for (int32_t i = 0; i < 4; i++) {
        bounds[i] = 0;
    }
    if (count < 0 || t->stride < 0 || t->height < 0) {
        return;
    }
    r.t = t;
    r.clip = (Box){0, 0, t->stride, t->height};
    for (int32_t at = 0; at < count;) {
        uint32_t head = load(words + at);
        uint32_t n = head >> 16;
        uint32_t op[DL_WORDS_MAX] = {head};
        if (n == 0 || n > (uint32_t)(count - at)) {
            break;
        }
        for (uint32_t i = 1; i < n && i < DL_WORDS_MAX; i++) {
            op[i] = load(words + at + i);
        }
        if (dl_command_ok(t, op)) {
            step(&r, op, words + at);
        }
        at += (int32_t)n;
    }
    if (!empty(r.touched)) {
        bounds[0] = r.touched.x0;
        bounds[1] = r.touched.y0;
        bounds[2] = r.touched.x1 - r.touched.x0;
        bounds[3] = r.touched.y1 - r.touched.y0;
    }
}

int32_t dl_run(const DlTarget *t, const uint32_t *words, int32_t count, int32_t bounds[4])
{
    for (int32_t i = 0; i < 4; i++) {
        bounds[i] = 0;
    }
    if (dl_check(t, words, count) != 0) {
        return DL_INVALID;
    }
    dl_draw(t, words, count, bounds);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
