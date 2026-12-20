/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_g2.h>
#include <kernel.h>

/* TRUECOL: the true-colour raster of ADR 0071 at 1024 x 768. Three gradients, a colour field,
 * filled panels and text, all XRGB words with no palette, then a panel that moves for FRAMES
 * frames with a page flip each frame. The assets are uploaded once; each frame is one batch of
 * g2_tc_fill and g2_tc_blit calls committed with a raster flip. */

#define WIDTH 1024
#define HEIGHT 768
#define FRAMES 240u
#define SHOW_MS 4000u
#define WAIT_MS 1000u
#define GLYPHS 32
#define TEXT_W (8 * GLYPHS)
#define TEXT_H 16
#define FIELD_W 256
#define FIELD_H 64
#define LINES 3

static uint32_t row[WIDTH];
static uint32_t text[TEXT_W * TEXT_H];
static uint32_t gradient[LINES], label[LINES], field;

static const char *const words[LINES] = {"CONS-32 TRUE COLOUR", "16,777,216 COLOURS, NO PALETTE",
                                         "WORD BANDS FROM THE PP"};
static const uint32_t ends[LINES][2] = {
    {0x001020A0u, 0x00A02060u}, {0x00203010u, 0x00F0C040u}, {0x00000000u, 0x00FFFFFFu}};

/* Channel c of a and b mixed i parts in n. */
static uint32_t mix(uint32_t a, uint32_t b, int32_t i, int32_t n, uint32_t shift)
{
    int32_t from = (int32_t)((a >> shift) & 255u);
    int32_t to = (int32_t)((b >> shift) & 255u);
    return (uint32_t)(from + (to - from) * i / n) << shift;
}

static Cons32DeviceStatus upload(uint32_t bytes, const uint32_t *words, uint32_t *asset)
{
    Cons32DeviceStatus status = g2_asset_alloc(bytes, 0, asset);
    return status == CONS32_DEVICE_OK
               ? g2_asset_upload(*asset, 0, (const uint8_t *)words, bytes, NULL)
               : status;
}

static Cons32DeviceStatus make_gradient(uint32_t line)
{
    for (int32_t i = 0; i < WIDTH; i++) {
        uint32_t a = ends[line][0], b = ends[line][1];
        row[i] = mix(a, b, i, WIDTH - 1, 16) | mix(a, b, i, WIDTH - 1, 8) |
                 mix(a, b, i, WIDTH - 1, 0);
    }
    return upload(4u * WIDTH, row, &gradient[line]);
}

/* Glyphs from the console font, white on a dark blue that brightens with the row. */
static Cons32DeviceStatus make_label(uint32_t line)
{
    uint8_t rows[TEXT_H];
    const char *s = words[line];
    for (int32_t g = 0; g < GLYPHS; g++) {
        uint32_t c = *s != 0 ? (uint8_t)*s++ : ' ';
        Cons32DeviceStatus status = g2_font_read(c, rows, 1u);
        if (status != CONS32_DEVICE_OK) {
            return status;
        }
        for (int32_t y = 0; y < TEXT_H; y++) {
            for (int32_t x = 0; x < 8; x++) {
                bool on = (rows[y] >> (7 - x)) & 1u;
                text[y * TEXT_W + g * 8 + x] = on ? 0x00FFFFFFu : 0x00101840u + 4u * (uint32_t)y;
            }
        }
    }
    return upload(4u * TEXT_W * TEXT_H, text, &label[line]);
}

/* Red across, green down and blue against red: a field of distinct colours. */
static Cons32DeviceStatus make_field(void)
{
    Cons32DeviceStatus status = g2_asset_alloc(4u * FIELD_W * FIELD_H, 0, &field);
    for (int32_t y = 0; y < FIELD_H && status == CONS32_DEVICE_OK; y++) {
        for (int32_t x = 0; x < FIELD_W; x++) {
            row[x] = (uint32_t)x << 16 | (uint32_t)(y * 4) << 8 | (uint32_t)(255 - x);
        }
        status = g2_asset_upload(field, 4u * FIELD_W * (uint32_t)y, (const uint8_t *)row,
                                 4u * FIELD_W, NULL);
    }
    return status;
}

/* One frame: the background, the panels, the field, the labels and the moving panel at t. */
static Cons32DeviceStatus frame(int32_t t, uint32_t *fence)
{
    Cons32DeviceStatus s = CONS32_DEVICE_OK;
    for (uint32_t i = 0; i < LINES && s == CONS32_DEVICE_OK; i++) {
        int32_t top = (int32_t)i * (HEIGHT / LINES);
        s = g2_tc_blit(0, top, WIDTH, HEIGHT / LINES, gradient[i], 0, 0, CONS32_G2_TC_REPEAT_ROW);
    }
    if (s == CONS32_DEVICE_OK) {
        s = g2_tc_fill(64, 120, 320, 200, 0x00E03030u);
    }
    if (s == CONS32_DEVICE_OK) {
        s = g2_tc_fill(224, 220, 320, 200, 0x0030E060u);
    }
    if (s == CONS32_DEVICE_OK) {
        s = g2_tc_blit(640, 140, FIELD_W, FIELD_H, field, 0, 4u * FIELD_W, 0);
    }
    for (uint32_t i = 0; i < LINES && s == CONS32_DEVICE_OK; i++) {
        s = g2_tc_blit(64, 40 + 24 * (int32_t)i, TEXT_W, TEXT_H, label[i], 0, 4u * TEXT_W, 0);
    }
    if (s == CONS32_DEVICE_OK) {
        s = g2_tc_fill(t % (WIDTH + 128) - 128, 560, 128, 96, 0x00FFD040u);
    }
    return s == CONS32_DEVICE_OK ? g2_tc_commit(CONS32_G2_RAW_FLIP_RASTER, fence) : s;
}

static Cons32DeviceStatus run(void)
{
    Cons32DeviceStatus status = make_field();
    uint32_t fence = 0;
    for (uint32_t i = 0; i < LINES && status == CONS32_DEVICE_OK; i++) {
        status = make_gradient(i);
        if (status == CONS32_DEVICE_OK) {
            status = make_label(i);
        }
    }
    for (uint32_t n = 0; n < FRAMES && status == CONS32_DEVICE_OK; n++) {
        status = frame((int32_t)n * 6, &fence);
        if (status == CONS32_DEVICE_OK) {
            status = g2_frame_wait(fence, CONS32_G2_PUBLISHED, WAIT_MS);
        }
    }
    return status;
}

int main(void)
{
    Cons32DeviceStatus status = g2_open(CONS32_G2_1024, CONS32_G2_TRUECOLOUR);
    if (status != CONS32_DEVICE_OK) {
        Print("TRUECOL needs a compact V2 device with true colour (%d)\n", status);
        return 1;
    }
    status = run();
    if (status == CONS32_DEVICE_OK) {
        Print("TRUECOL %u frames in true colour\n", FRAMES);
        TaskSleep(SHOW_MS);
    } else {
        Print("TRUECOL failed with status %d\n", status);
    }
    (void)g2_close();
    return status == CONS32_DEVICE_OK ? 0 : 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
