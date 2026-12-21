/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

/* True colour (spec/abi/libg2-v1.md#true-colour, ADR 0071). Each operation is one word band of
 * its own target, a raster back surface over the operation's rectangle, so a single DRAW covers
 * the whole target and the band replays only DRAW and ENDB. The batch is raw list mode: the list
 * is built here and written at the commit, and the targets, views and the two programs are
 * written to their slots as each operation is added. */

#define TC_LIST_WORDS 192u
#define TC_FIRST_TARGET 3u /* slots 3 to 16 hold targets, 17 to 30 views */
#define TC_FIRST_VIEW (TC_FIRST_TARGET + CONS32_G2_TC_OPS)
#define TC_FILL_SLOT 160u
#define TC_BLIT_SLOT 161u
#define TC_BAND_BYTES 32768u /* one output bank */
#define TC_WORD_BANDS 0x22010060u
#define TC_PROG(pairs, slot) (0x11000000u | ((pairs) - 1u) << 8 | (slot))
#define TC_SURF0(slot) (0x10000000u | (uint32_t)(slot) << 8)
#define TC_UNI0 0x12010000u
#define TC_DRAW 0x20020000u
#define TC_ENDB 0x23000000u

/* LDU R1, U0 / RESULT R1. */
static const uint32_t fill_program[CONS32_GFX2_SLOT_WORDS] = {0, 0x50880000u, 0, 0x68100000u};

/* LDX R1 / SHL R1, 2 / LDY R2 / LDU R3, U0 / AND R2, R3 / a word TEX of S0 at (R1, R2) with REG
 * into R4 / RESULT R4. */
static const uint32_t blit_program[CONS32_GFX2_SLOT_WORDS] = {
    0, 0x54800000u, 0, 0x18980002u, 0, 0x59000000u,
    0, 0x51880000u, 0, 0x0D230000u, 0x19085000u, 0, 0, 0x68400000u};

static struct {
    uint32_t ops;
    uint32_t words;
    uint32_t list[TC_LIST_WORDS];
} batch;

void g2_tc_reset(void)
{
    batch.ops = 0;
    batch.words = 0;
}

/* The session in true colour and raw mode, which the first operation of a session enters. */
static Cons32DeviceStatus tc_access(void)
{
    Cons32DeviceStatus status = g2_access();
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (!g2_state.truecolour) {
        return CONS32_DEVICE_INVALID;
    }
    return g2_state.raw ? CONS32_DEVICE_OK : g2_raw_begin();
}

/* Clips the rectangle to the screen; false when nothing is left. dx and dy receive how far the
 * origin moved. */
static bool tc_clip(int32_t *r, int32_t *dx, int32_t *dy)
{
    int32_t right = g2_state.mode == CONS32_G2_1024 ? 1024 : 640;
    int32_t bottom = g2_state.mode == CONS32_G2_1024 ? 768 : 480;
    *dx = r[0] < 0 ? -r[0] : 0;
    *dy = r[1] < 0 ? -r[1] : 0;
    r[0] += *dx;
    r[1] += *dy;
    r[2] -= *dx;
    r[3] -= *dy;
    if (r[2] > right - r[0]) {
        r[2] = right - r[0];
    }
    if (r[3] > bottom - r[1]) {
        r[3] = bottom - r[1];
    }
    return r[2] > 0 && r[3] > 0;
}

/* The operation's target, then its band: optional SURF, PROG, UNI U0, BANDS, DRAW, ENDB. */
static Cons32DeviceStatus tc_emit(const int32_t *r, uint32_t program, uint32_t view, uint32_t u0)
{
    uint32_t pitch = g2_state.mode == CONS32_G2_1024 ? 4096u : 2560u;
    uint32_t bytes = (uint32_t)r[2] * 4u;
    uint32_t slot = TC_FIRST_TARGET + batch.ops;
    uint32_t band = TC_BAND_BYTES / bytes;
    uint32_t target[CONS32_GFX2_SLOT_WORDS] = {
        (uint32_t)r[1] * pitch + (uint32_t)r[0] * 4u, (uint32_t)r[3] << 16 | bytes, pitch,
        GFX2_SURFACE_WORD3(GFX2_FORMAT_8BPP, GFX2_ROLE_RASTER_BACK)};
    Cons32DeviceStatus status = g2_raw_slot(slot, target);
    uint32_t *out = batch.list + batch.words;

    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (view != 0) {
        *out++ = TC_SURF0(view);
    }
    *out++ = program == TC_FILL_SLOT ? TC_PROG(2u, TC_FILL_SLOT) : TC_PROG(7u, TC_BLIT_SLOT);
    *out++ = TC_UNI0;
    *out++ = u0;
    *out++ = TC_WORD_BANDS | slot;
    *out++ = band < (uint32_t)r[3] ? band : (uint32_t)r[3];
    *out++ = TC_DRAW;
    *out++ = 0;
    *out++ = (uint32_t)r[3] << 16 | (uint32_t)r[2];
    *out++ = TC_ENDB;
    batch.words = (uint32_t)(out - batch.list);
    batch.ops++;
    return CONS32_DEVICE_OK;
}

/* The programs go first in each batch. The device keeps slots across commits (ADR 0038), but raw
 * mode and another screen owner may change them, and two slots cost little to write again. */
static Cons32DeviceStatus tc_begin_op(void)
{
    Cons32DeviceStatus status = tc_access();
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (batch.ops == CONS32_G2_TC_OPS) {
        return CONS32_DEVICE_NO_SPACE;
    }
    if (batch.ops == 0) {
        status = g2_raw_slot(TC_FILL_SLOT, fill_program);
    }
    if (batch.ops == 0 && status == CONS32_DEVICE_OK) {
        status = g2_raw_slot(TC_BLIT_SLOT, blit_program);
    }
    return status;
}

Cons32DeviceStatus g2_tc_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgb)
{
    int32_t r[4] = {x, y, w, h};
    int32_t dx, dy;
    Cons32DeviceStatus status = tc_begin_op();

    if (status != CONS32_DEVICE_OK || !tc_clip(r, &dx, &dy)) {
        return status;
    }
    return tc_emit(r, TC_FILL_SLOT, 0, rgb & 0xFFFFFFu);
}

/* The view is the asset's rows the clipped rectangle reads, as a managed 8 bpp input. */
Cons32DeviceStatus g2_tc_blit(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t asset,
                              uint32_t offset, uint32_t stride, uint32_t flags)
{
    int32_t r[4] = {x, y, w, h};
    int32_t dx, dy;
    bool repeat = (flags & CONS32_G2_TC_REPEAT_ROW) != 0;
    Cons32DeviceStatus status = (flags & ~CONS32_G2_TC_REPEAT_ROW) != 0 ? CONS32_DEVICE_INVALID
                                                                : tc_begin_op();

    if (status != CONS32_DEVICE_OK || !tc_clip(r, &dx, &dy)) {
        return status;
    }
    uint32_t view = TC_FIRST_VIEW + batch.ops;
    uint32_t first = offset + (uint32_t)dx * 4u + (repeat ? 0u : (uint32_t)dy * stride);
    status = g2_raw_managed(view, asset, first, (uint32_t)r[2] * 4u,
                            repeat ? 1u : (uint32_t)r[3], repeat ? (uint32_t)r[2] * 4u : stride,
                            CONS32_G2_INPUT8);
    return status == CONS32_DEVICE_OK ? tc_emit(r, TC_BLIT_SLOT, view, repeat ? 0 : 0xFFFFu)
                                      : status;
}

/* END closes the list; the batch empties whether or not the commit is accepted. */
Cons32DeviceStatus g2_tc_commit(uint32_t flags, uint32_t *fence)
{
    Cons32DeviceStatus status = tc_access();

    if (status == CONS32_DEVICE_OK) {
        batch.list[batch.words++] = 0;
        status = g2_raw_words(0, batch.list, batch.words);
    }
    g2_tc_reset();
    return status == CONS32_DEVICE_OK ? g2_raw_commit(flags, fence) : status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
