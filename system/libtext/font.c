/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"

#include <stdlib.h>
#include <string.h>

/* At most 32 G2 assets are available. Each open font consumes two of them. */
#define FONT_LIMIT 16u
static Font *fonts[FONT_LIMIT];
static Font *pending;

static void cleanup(void)
{
    text_clear_runs();
    free(pending);
    pending = NULL;
    for (uint32_t i = 0; i < FONT_LIMIT; i++) {
        free(fonts[i]);
        fonts[i] = NULL;
    }
}

Font *text_find_font(TextFont id)
{
    for (uint32_t i = 0; i < FONT_LIMIT; i++) {
        Font *font = fonts[i];
        if (font && font->id == id && gc_context(font->ctx)) {
            return font;
        }
    }
    return NULL;
}

/* After loss CORE retains the allocations but retires their views. Rebuild
 * views lazily, keeping both copies stale until a submission succeeds. */
Cons32DeviceStatus text_resident(Font *font)
{
    if (font->epoch != gc_epoch()) {
        text_invalidate(font, false);
        font->epoch = gc_epoch();
        font->view[0] = 0;
        font->view[1] = 0;
    }
    CoreSurface s = {
        0, TEXT_COLUMNS * 8, TEXT_HEIGHT * font->lines, TEXT_COLUMNS, 1, CORE_VRAM, CORE_READ_ONLY,
        0};
    for (uint32_t i = 0; i < 2; i++) {
        if (!font->resource[i]) {
            Cons32DeviceStatus status = core_alloc(
                font->ctx, CORE_VRAM, TEXT_LINE_BYTES * font->lines, CORE_PAGE, &font->resource[i]);
            if (status != CONS32_DEVICE_OK) {
                return status;
            }
        }
        if (!font->view[i]) {
            Cons32DeviceStatus status = core_view(font->ctx, font->resource[i], &s, &font->view[i]);
            if (status != CONS32_DEVICE_OK) {
                return status;
            }
        }
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus release_copies(Font *font)
{
    for (uint32_t i = 0; i < 2; i++) {
        if (font->resource[i]) {
            Cons32DeviceStatus status = core_release(font->ctx, font->resource[i]);
            if (status != CONS32_DEVICE_OK) {
                return status;
            }
            font->resource[i] = 0;
            font->view[i] = 0;
        }
    }
    return CONS32_DEVICE_OK;
}

/* A handover can interrupt rollback after the first allocation. Retain
 * the handles privately until release succeeds or CORE closes the session.
 * Drain this one pending open before reserving any further storage. */
static Cons32DeviceStatus drain(void)
{
    if (!pending) {
        return CONS32_DEVICE_OK;
    }
    Cons32DeviceStatus status = release_copies(pending);
    if (status == CONS32_DEVICE_OK) {
        free(pending);
        pending = NULL;
    }
    return status;
}

Cons32DeviceStatus text_open(CoreContext ctx, const uint8_t *rows, uint32_t lines, TextFont *out)
{
    if (!gc_context(ctx) || !gc_buffer(out, sizeof(*out)) || !lines || lines > 256 ||
        (rows && !gc_bytes(rows, TEXT_FONT_BYTES))) {
        return CONS32_DEVICE_INVALID;
    }
    Cons32DeviceStatus status = drain();
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    uint32_t i = 0;
    while (i < FONT_LIMIT && fonts[i]) {
        i++;
    }
    if (i == FONT_LIMIT || !gc_on_close(cleanup)) {
        return CONS32_DEVICE_NO_SPACE;
    }
    Font *font = calloc(1, sizeof(Font));
    if (!font) {
        return CONS32_DEVICE_NO_SPACE;
    }
    font->ctx = ctx;
    font->id = gc_gen();
    font->lines = lines;
    font->epoch = gc_epoch();
    if (!font->id) {
        free(font);
        return CONS32_DEVICE_NO_SPACE;
    }
    if (rows) {
        memcpy(font->rows, rows, TEXT_FONT_BYTES);
    } else {
        status = gc_font_read(font->rows);
    }
    if (status == CONS32_DEVICE_OK) {
        status = text_resident(font);
    }
    if (status != CONS32_DEVICE_OK) {
        pending = font;
        Cons32DeviceStatus rollback = drain();
        return rollback == CONS32_DEVICE_OK ? status : rollback;
    }
    fonts[i] = font;
    *out = font->id;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus text_reload(TextFont id, const uint8_t *rows)
{
    Font *font = text_find_font(id);
    if (!font || (rows && !gc_bytes(rows, TEXT_FONT_BYTES))) {
        return CONS32_DEVICE_INVALID;
    }
    if (font->frozen) {
        return CONS32_DEVICE_BUSY;
    }
    if (rows) {
        memcpy(font->rows, rows, TEXT_FONT_BYTES);
    } else {
        /* A failed device read can have written a prefix of the font. */
        uint8_t *snapshot = malloc(TEXT_FONT_BYTES);
        if (!snapshot) {
            return CONS32_DEVICE_NO_SPACE;
        }
        Cons32DeviceStatus status = gc_font_read(snapshot);
        if (status == CONS32_DEVICE_OK) {
            memcpy(font->rows, snapshot, TEXT_FONT_BYTES);
        }
        free(snapshot);
        if (status != CONS32_DEVICE_OK) {
            return status;
        }
    }
    text_invalidate(font, true);
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus text_close(TextFont id)
{
    Font *font = text_find_font(id);
    if (!font) {
        return CONS32_DEVICE_INVALID;
    }
    if (font->runs) {
        return CONS32_DEVICE_BUSY;
    }
    for (uint32_t i = 0; i < 2; i++) {
        if (font->resource[i]) {
            Cons32DeviceStatus pin = gc_pin_status(font->resource[i]);
            if (pin != CONS32_DEVICE_OK) {
                return pin;
            }
        }
    }
    Cons32DeviceStatus status = release_copies(font);
    if (status == CONS32_DEVICE_OK) {
        for (uint32_t i = 0; i < FONT_LIMIT; i++) {
            if (fonts[i] == font) {
                fonts[i] = NULL;
                break;
            }
        }
        free(font);
    }
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
