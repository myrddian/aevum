/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#include <string.h>

#include "../include/software_font.h"

/* The visible part of area: inside the clip, and inside the pixel buffer. Empty gives w or h of 0. */
KitRect kit_visible(const KitCanvas *canvas, KitRect area)
{
    int32_t x0 = area.x > canvas->clip.x ? area.x : canvas->clip.x;
    int32_t y0 = area.y > canvas->clip.y ? area.y : canvas->clip.y;
    int32_t x1 = area.x + area.w < canvas->clip.x + canvas->clip.w ? area.x + area.w : canvas->clip.x + canvas->clip.w;
    int32_t y1 = area.y + area.h < canvas->clip.y + canvas->clip.h ? area.y + area.h : canvas->clip.y + canvas->clip.h;
    x0 = x0 < 0 ? 0 : x0;
    y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > canvas->stride ? canvas->stride : x1;
    y1 = y1 > canvas->height ? canvas->height : y1;
    KitRect r = {x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0};
    return r;
}

static void put(KitCanvas *canvas, int32_t x, int32_t y, uint8_t value)
{
    KitRect one = {x, y, 1, 1};
    KitRect seen = kit_visible(canvas, one);

    if (seen.w && seen.h) {
        canvas->pixels[y * canvas->stride + x] = value;
    }
}

static uint8_t role_color(const KitCanvas *canvas, uint8_t role)
{
    return canvas->theme->role[role % KIT_ROLES];
}

void kit_fill_color(KitCanvas *canvas, KitRect area, uint8_t color)
{
    KitRect r = kit_visible(canvas, area);
    if (canvas->list) {
        if (r.w && r.h) {
            kit_record_fill(canvas, r, color);
        }
        return;
    }
    for (int32_t y = r.y; y < r.y + r.h; y++) {
        memset(canvas->pixels + y * canvas->stride + r.x, color, (size_t)r.w);
    }
}

void kit_fill(KitCanvas *canvas, KitRect area, uint8_t role)
{
    kit_fill_color(canvas, area, role_color(canvas, role));
}

/* A one pixel edge: light on the top and left of a raised box, dark on the bottom and right, and
 * the other way round for a sunken one. The bottom and right edges own the corners they share. */
void kit_bevel(KitCanvas *canvas, KitRect area, bool raised)
{
    if (area.w < 2 || area.h < 2) {
        return;
    }
    uint8_t top = role_color(canvas, raised ? KIT_ROLE_LIGHT : KIT_ROLE_DARK);
    uint8_t bottom = role_color(canvas, raised ? KIT_ROLE_DARK : KIT_ROLE_LIGHT);
    kit_fill_color(canvas, area, role_color(canvas, KIT_ROLE_FACE));
    kit_fill_color(canvas, (KitRect){area.x, area.y, area.w, 1}, top);
    kit_fill_color(canvas, (KitRect){area.x, area.y, 1, area.h}, top);
    kit_fill_color(canvas, (KitRect){area.x, area.y + area.h - 1, area.w, 1}, bottom);
    kit_fill_color(canvas, (KitRect){area.x + area.w - 1, area.y, 1, area.h}, bottom);
}

static void glyph(KitCanvas *canvas, int32_t x, int32_t y, uint8_t ch, uint8_t fg, uint8_t bg)
{
    const volatile uint8_t *rows = software_font() + (uint32_t)ch * KIT_GLYPH_H;
    for (int32_t row = 0; row < KIT_GLYPH_H; row++) {
        uint8_t bits = rows[row];
        for (int32_t col = 0; col < KIT_GLYPH_W; col++) {
            put(canvas, x + col, y + row, (bits & (0x80u >> col)) ? fg : bg);
        }
    }
}

/* A glyph wholly inside the clip and the buffer: each row is written straight, without a clip
 * test per pixel, which a page of code would otherwise pay for every pixel of every character. */
static void glyph_whole(KitCanvas *canvas, int32_t x, int32_t y, uint8_t ch, uint8_t fg, uint8_t bg)
{
    const volatile uint8_t *rows = software_font() + (uint32_t)ch * KIT_GLYPH_H;
    uint8_t *line = canvas->pixels + y * canvas->stride + x;
    for (int32_t row = 0; row < KIT_GLYPH_H; row++, line += canvas->stride) {
        uint32_t bits = rows[row];
        for (int32_t col = 0; col < KIT_GLYPH_W; col++, bits <<= 1) {
            line[col] = (bits & 0x80u) ? fg : bg;
        }
    }
}

/* Records the glyphs of count that are at least partly visible, the clip cutting the rest. */
static void record_text(KitCanvas *canvas, int32_t x, int32_t y, const char *text, int32_t count, uint8_t fg,
                        uint8_t bg, bool smooth)
{
    KitRect seen = kit_visible(canvas, (KitRect){x, y, count * KIT_GLYPH_W, KIT_GLYPH_H});
    if (!seen.w || !seen.h) {
        return;
    }
    int32_t first = (seen.x - x) / KIT_GLYPH_W;
    int32_t last = (seen.x + seen.w - 1 - x) / KIT_GLYPH_W;
    kit_record_text(canvas, x + first * KIT_GLYPH_W, y, text + first, last - first + 1, fg, bg, smooth);
}

void kit_text_styled(KitCanvas *canvas, int32_t x, int32_t y, const char *text, int32_t count, uint8_t fg, uint8_t bg,
                     bool smooth)
{
    if (count <= 0) {
        return;
    }
    if (canvas->list) {
        record_text(canvas, x, y, text, count, fg, bg, smooth);
        return;
    }
    for (int32_t i = 0; i < count; i++, x += KIT_GLYPH_W) {
        KitRect cell = {x, y, KIT_GLYPH_W, KIT_GLYPH_H};
        KitRect seen = kit_visible(canvas, cell);
        if (seen.w == KIT_GLYPH_W && seen.h == KIT_GLYPH_H) {
            glyph_whole(canvas, x, y, (uint8_t)text[i], fg, bg);
        } else if (seen.w && seen.h) {
            glyph(canvas, x, y, (uint8_t)text[i], fg, bg);
        }
    }
}

void kit_text_face(KitCanvas *canvas, int32_t x, int32_t y, const char *text, uint8_t fg_role, uint8_t bg_role,
                   bool smooth)
{
    kit_text_styled(canvas, x, y, text, (int32_t)strlen(text), role_color(canvas, fg_role),
                    role_color(canvas, bg_role), smooth);
}

void kit_text(KitCanvas *canvas, int32_t x, int32_t y, const char *text, uint8_t fg_role, uint8_t bg_role)
{
    kit_text_face(canvas, x, y, text, fg_role, bg_role, false);
}

/* Recording with no stock surface, an icon is drawn into the page over KIT_CANVAS_KEY and recorded as KEYED. */
static KitRect icon_page(KitCanvas *canvas, int32_t x, int32_t y)
{
    KitRect seen = kit_visible(canvas, (KitRect){x, y, KIT_ICON_SIZE, KIT_ICON_SIZE});
    for (int32_t row = seen.y; row < seen.y + seen.h; row++) {
        memset(canvas->pixels + row * canvas->stride + seen.x, KIT_CANVAS_KEY, (size_t)seen.w);
    }
    return seen;
}

/* The desktop's stock surface has icon i at (0, 16 i) and beside it how it looks disabled. */
static void icon_surface(KitCanvas *canvas, int32_t x, int32_t y, uint32_t icon, bool disabled)
{
    KitRect seen = kit_visible(canvas, (KitRect){x, y, KIT_ICON_SIZE, KIT_ICON_SIZE});
    KitRect from = {(disabled ? KIT_ICON_SIZE : 0) + seen.x - x, (int32_t)icon * KIT_ICON_SIZE + seen.y - y, seen.w,
                    seen.h};
    if (seen.w && seen.h) {
        kit_record_surface(canvas, canvas->theme->icon_surface, from, seen.x, seen.y, canvas->theme->icon_key);
    }
}

/* A disabled icon keeps every second pixel, in the dark role. */
void kit_icon(KitCanvas *canvas, int32_t x, int32_t y, uint32_t icon, bool disabled)
{
    const struct KitTheme *theme = canvas->theme;
    if (icon >= theme->icon_count || (canvas->list && kit_record_full(canvas))) {
        return;
    }
    if (canvas->list && theme->icon_surface) {
        icon_surface(canvas, x, y, icon, disabled);
        return;
    }
    const uint8_t *icons = theme->icon_surface ? kit_atlas() : theme->icons;
    if (!icons || !canvas->pixels) {
        return;
    }
    KitRect whole = {x, y, KIT_ICON_SIZE, KIT_ICON_SIZE};
    KitRect seen = canvas->list ? icon_page(canvas, x, y) : kit_visible(canvas, whole);
    if (!seen.w || !seen.h) {
        return;
    }
    // Clipped once: each visible row of the bitmap is written straight into its row of pixels.
    const uint8_t *bitmap = icons + icon * KIT_ICON_SIZE * KIT_ICON_SIZE;
    uint8_t dark = role_color(canvas, KIT_ROLE_DARK);
    for (int32_t row = seen.y - y; row < seen.y + seen.h - y; row++) {
        const uint8_t *from = bitmap + row * KIT_ICON_SIZE;
        uint8_t *to = canvas->pixels + (y + row) * canvas->stride + x;
        int32_t end = seen.x + seen.w - x;
        if (!disabled) {
            for (int32_t col = seen.x - x; col < end; col++) {
                if (from[col]) {
                    to[col] = from[col];
                }
            }
            continue;
        }
        for (int32_t col = seen.x - x; col < end; col++) {
            if (from[col] && !((row + col) & 1)) {
                to[col] = dark;
            }
        }
    }
    if (canvas->list) {
        kit_record_pixels(canvas, seen, KIT_CANVAS_KEY);
    }
}

void kit_canvas_pixels(KitCanvas *canvas, KitRect r, bool keyed)
{
    KitRect seen = canvas->list && canvas->pixels ? kit_visible(canvas, r) : (KitRect){0, 0, 0, 0};
    if (seen.w && seen.h) {
        kit_record_pixels(canvas, seen, keyed ? (int32_t)KIT_CANVAS_KEY : -1);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
