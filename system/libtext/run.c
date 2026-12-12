/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

#define RUN_BUCKETS 128u

static Run *buckets[RUN_BUCKETS];

static Run **lookup(TextRun id)
{
    Run **link = &buckets[id % RUN_BUCKETS];
    while (*link && (*link)->id != id) {
        link = &(*link)->next;
    }
    return link;
}

Run *text_find_run(TextRun id)
{
    Run *run = *lookup(id);
    return run && gc_context(run->font->ctx) ? run : NULL;
}

void text_clear_runs(void)
{
    for (uint32_t i = 0; i < RUN_BUCKETS; i++) {
        while (buckets[i]) {
            Run *run = buckets[i];
            buckets[i] = run->next;
            free(run);
        }
    }
}

/* Zero is the uninstalled generation. Invalidate both copies on wrap. */
static void changed(Run *run)
{
    run->revision++;
    if (!run->revision) {
        run->revision = 1;
    }
    run->installed[0] = 0;
    run->installed[1] = 0;
}

void text_invalidate(Font *font, bool reload)
{
    for (uint32_t i = 0; i < RUN_BUCKETS; i++) {
        for (Run *run = buckets[i]; run; run = run->next) {
            if (run->font == font) {
                if (reload) {
                    changed(run);
                } else {
                    run->last = 0;
                    run->installed[0] = 0;
                    run->installed[1] = 0;
                }
            }
        }
    }
}

/* Each line has 32 four-byte groups. A full line has shift count zero. */
static uint32_t span(uint32_t width)
{
    return UINT32_MAX >> (32u - width / 4u);
}

static bool place(Font *font, Run *run)
{
    uint32_t mask = span(run->width);
    for (uint32_t line = 0; line < font->lines; line++) {
        for (uint32_t x = 0; x + run->width <= TEXT_COLUMNS; x += 4) {
            uint32_t region = mask << (x / 4);
            if (!(region & font->used[line])) {
                font->used[line] |= region;
                run->column = x;
                run->line = line;
                return true;
            }
        }
    }
    return false;
}

Cons32DeviceStatus text_reserve(TextFont id, uint32_t capacity, TextRun *out)
{
    Font *font = text_find_font(id);
    if (!font || !capacity || capacity > TEXT_COLUMNS || !gc_buffer(out, sizeof(*out))) {
        return CONS32_DEVICE_INVALID;
    }
    uint32_t width = (capacity + 3u) & ~3u;
    Run *run = malloc(sizeof(Run) + width * TEXT_HEIGHT);
    if (!run) {
        return CONS32_DEVICE_NO_SPACE;
    }
    memset(run, 0, sizeof(*run));
    run->width = width;
    run->id = gc_gen();
    if (!run->id || !place(font, run)) {
        free(run);
        return CONS32_DEVICE_NO_SPACE;
    }
    run->pixels = (uint8_t *)(run + 1);
    run->font = font;
    run->revision = 1;
    run->capacity = capacity;
    uint32_t bucket = run->id % RUN_BUCKETS;
    run->next = buckets[bucket];
    buckets[bucket] = run;
    font->runs++;
    *out = run->id;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus text_release(TextRun id)
{
    Run **link = lookup(id);
    Run *run = *link;
    if (!run || !gc_context(run->font->ctx)) {
        return CONS32_DEVICE_INVALID;
    }
    Font *font = run->font;
    if (run->frozen) {
        return CONS32_DEVICE_BUSY;
    }
    if (run->last && font->epoch == gc_epoch()) {
        Cons32DeviceStatus status = core_wait(font->ctx, run->last, CORE_PUBLISHED, 0);
        if (status != CONS32_DEVICE_OK) {
            return status == CONS32_DEVICE_PENDING ? CONS32_DEVICE_BUSY : status;
        }
    }
    font->used[run->line] &= ~(span(run->width) << (run->column / 4));
    font->runs--;
    *link = run->next;
    free(run);
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus text_set(TextRun id, const uint8_t *glyphs, uint32_t count)
{
    Run *run = text_find_run(id);
    if (!run || count > run->capacity || !gc_bytes(glyphs, count)) {
        return CONS32_DEVICE_INVALID;
    }
    if (run->frozen) {
        return CONS32_DEVICE_BUSY;
    }
    if (run->count != count || (count && memcmp(run->glyphs, glyphs, count))) {
        if (count) {
            memcpy(run->glyphs, glyphs, count);
        }
        run->count = count;
        changed(run);
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus text_measure(TextRun id, CoreRect *bounds)
{
    Run *run = text_find_run(id);
    if (!run || !gc_buffer(bounds, sizeof(*bounds))) {
        return CONS32_DEVICE_INVALID;
    }
    CoreRect area = {0, 0, run->count * 8u, TEXT_HEIGHT};
    *bounds = area;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus text_revision(TextRun id, uint32_t *out)
{
    Run *run = text_find_run(id);
    if (!run || !gc_buffer(out, sizeof(*out))) {
        return CONS32_DEVICE_INVALID;
    }
    *out = run->revision;
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
