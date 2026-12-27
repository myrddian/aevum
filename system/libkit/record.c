/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#include <string.h>

#include "../drawlist/drawlist.h"

/* What the list being recorded holds: the last clip emitted, the (fg, bg, font) triple in each style slot, and
 * whether a command has failed to fit. It belongs to the list, whichever canvas records into it, and
 * to one list at a time. When the list is another, or its count is not what the last command left,
 * something else wrote or reset it, and nothing is assumed: the clip and the styles are emitted
 * afresh and the list has room again. So a list that overflowed stays full for every canvas until it
 * is reset or another list is recorded. */
#define TEXT_CHUNK 128

static struct {
    const DlList *list;
    const uint32_t *words;
    int32_t mark;
    bool clipped;
    KitRect clip;
    uint32_t pair[DL_STYLES]; /* fg | bg << 8 | 1 << 16 | smooth << 17, or 0 for a slot not yet emitted */
    int32_t next;             /* the slot to reassign when all are in use */
    bool overflow;
} rec;

static void sync(const DlList *list)
{
    if (rec.list == list && rec.words == list->words && rec.mark == list->count) {
        return;
    }
    rec.list = list;
    rec.words = list->words;
    rec.mark = list->count;
    rec.overflow = false;
    rec.clipped = false;
    for (int32_t i = 0; i < DL_STYLES; i++) {
        rec.pair[i] = 0;
    }
    rec.next = 0;
}

/* After a dl_ call: on failure the list and the canvas overflow, and on success the list's new count
 * is noted. */
static bool wrote(KitCanvas *canvas, bool ok)
{
    if (!ok) {
        rec.overflow = true;
        canvas->overflow = true;
        return false;
    }
    rec.mark = canvas->list->count;
    return true;
}

/* The clip within the canvas, as dl_run will meet it with the target, never of negative size. */
static KitRect clip_of(const KitCanvas *canvas)
{
    KitRect c = canvas->clip;
    int32_t x0 = c.x > 0 ? c.x : 0;
    int32_t y0 = c.y > 0 ? c.y : 0;
    int32_t x1 = c.x + c.w < canvas->stride ? c.x + c.w : canvas->stride;
    int32_t y1 = c.y + c.h < canvas->height ? c.y + c.h : canvas->height;
    return (KitRect){x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0};
}

void kit_record_forget(void)
{
    rec.list = NULL;
}

bool kit_record_full(KitCanvas *canvas)
{
    if (!canvas->overflow) {
        sync(canvas->list);
        canvas->overflow = rec.overflow;
    }
    return canvas->overflow;
}

/* Readies the list for a command: false when the list has overflowed or does now. */
static bool begin(KitCanvas *canvas)
{
    if (kit_record_full(canvas)) {
        return false;
    }
    KitRect c = clip_of(canvas);
    if (rec.clipped && c.x == rec.clip.x && c.y == rec.clip.y && c.w == rec.clip.w && c.h == rec.clip.h) {
        return true;
    }
    if (!wrote(canvas, dl_clip(canvas->list, c.x, c.y, c.w, c.h))) {
        return false;
    }
    rec.clipped = true;
    rec.clip = c;
    return true;
}

/* The slot holding (fg, bg, smooth), emitting STYLE into a free one, or else into the next in turn:
 * -1 on overflow. */
static int32_t style(KitCanvas *canvas, uint8_t fg, uint8_t bg, bool smooth)
{
    uint32_t pair = fg | (uint32_t)bg << 8 | 1u << 16 | (smooth ? 1u << 17 : 0u);
    int32_t slot = -1;
    for (int32_t i = 0; i < DL_STYLES; i++) {
        if (rec.pair[i] == pair) {
            return i;
        }
        if (!rec.pair[i] && slot < 0) {
            slot = i;
        }
    }
    if (slot < 0) {
        slot = rec.next;
        rec.next = (rec.next + 1) % DL_STYLES;
    }
    if (!wrote(canvas, dl_style_font(canvas->list, slot, fg, bg, smooth))) {
        return -1;
    }
    rec.pair[slot] = pair;
    return slot;
}

void kit_record_fill(KitCanvas *canvas, KitRect seen, uint8_t color)
{
    if (begin(canvas)) {
        wrote(canvas, dl_fill(canvas->list, seen.x, seen.y, seen.w, seen.h, color));
    }
}

void kit_record_text(KitCanvas *canvas, int32_t x, int32_t y, const char *text, int32_t count, uint8_t fg, uint8_t bg,
                     bool smooth)
{
    uint8_t styles[TEXT_CHUNK];
    if (!begin(canvas)) {
        return;
    }
    int32_t slot = style(canvas, fg, bg, smooth);
    if (slot < 0) {
        return;
    }
    memset(styles, (int)slot, sizeof styles);
    for (int32_t at = 0; at < count; at += TEXT_CHUNK) {
        int32_t n = count - at < TEXT_CHUNK ? count - at : TEXT_CHUNK;
        const uint8_t *chars = (const uint8_t *)text + at;
        if (!wrote(canvas, dl_text(canvas->list, x + at * KIT_GLYPH_W, y, chars, styles, n))) {
            return;
        }
    }
}

void kit_record_pixels(KitCanvas *canvas, KitRect seen, int32_t key)
{
    if (begin(canvas)) {
        wrote(canvas, dl_pixels(canvas->list, seen.x, seen.y, seen.w, seen.h, key));
    }
}

void kit_record_surface(KitCanvas *canvas, int32_t surface, KitRect source, int32_t x, int32_t y, int32_t key)
{
    const int32_t from[4] = {source.x, source.y, source.w, source.h};
    if (begin(canvas)) {
        wrote(canvas, dl_surface(canvas->list, surface, from, x, y, key));
    }
}

/* One shape command, already encoded, of count words. */
void kit_record_command(KitCanvas *canvas, const uint32_t *words, int32_t count)
{
    if (!begin(canvas)) {
        return;
    }
    DlList *l = canvas->list;
    bool fits = l->capacity - l->count >= count;
    if (fits) {
        memcpy(l->words + l->count, words, (size_t)count * sizeof *words);
        l->count += count;
    }
    wrote(canvas, fits);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
