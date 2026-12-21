/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

/* A small game loop for PIXEL exports. Compile with LIBGFX and libc.
 * Run SPRPLAY /WORK/HERO.SPR after saving and exporting in the editor. */
#include <cons32.h>
#include <cons32_gfx.h>
#include <kernel.h>
#include <string.h>

typedef struct {
    uint32_t magic, side, frames, visible;
    uint8_t ticks[8];
} Header;

static Header art;
static uint32_t atlas[1024];
static bool arrows[4];
static uint32_t pixels[8][64 * 64 / 4];

/* Unpack each 8x8 tile once. Each input nibble covers a 2x2 raster square. */
static void expand(void)
{
    uint32_t stride = art.side * 2;
    uint32_t tile = 0;
    for (uint32_t frame = 0; frame < art.frames; frame++) {
        uint8_t *out = (uint8_t *)pixels[frame];
        for (uint32_t y = 0; y < art.side; y += 8) {
            for (uint32_t x = 0; x < art.side; x += 8) {
                for (uint32_t v = 0; v < 8; v++) {
                    uint32_t row = atlas[tile++];
                    uint8_t *dst = out + 2 * ((y + v) * stride + x);
                    for (uint32_t u = 0; u < 16; u += 2) {
                        uint8_t colour = row & 15;
                        dst[u] = dst[u + 1] = colour;
                        dst[stride + u] = dst[stride + u + 1] = colour;
                        row >>= 4;
                    }
                }
            }
        }
    }
}

/* Use the project's timing, and the separate, device-ready tile bytes. */
static bool load(const char *path)
{
    char name[256];
    KFileStat stat;
    int32_t size = FileReadAt(path, (uint8_t *)&art, sizeof art, 0);
    if (strlen(path) + 5 > sizeof name || size < (int32_t)sizeof art || art.magic != 0x31525053u ||
        !art.frames || art.frames > 8 || (art.side != 8 && art.side != 16 && art.side != 32) ||
        size != (int32_t)(sizeof art + art.frames * 3 * art.side * art.side)) {
        return false;
    }
    for (uint32_t i = 0; i < art.frames; i++) {
        if (!art.ticks[i] || art.ticks[i] > 20) {
            return false;
        }
    }
    strcpy(name, path);
    strcpy(name + strlen(path), ".TIL");
    uint32_t bytes = art.side * art.side * art.frames / 2;
    return !FileStat(name, &stat) && stat.size == bytes &&
           FileRead(name, (uint8_t *)atlas, bytes) == (int32_t)bytes;
}

static bool setup(void)
{
    static const uint32_t palette[16] = {
        0x384464, 0x1d2b53, 0x7e2553, 0x008751, 0xab5236, 0x5f574f, 0xc2c3c7, 0xfff1e8,
        0xff004d, 0xffa300, 0xffec27, 0x00e436, 0x29adff, 0x83769c, 0xff77a8, 0xffccaa,
    };
    expand();
    for (uint32_t i = 0; i < 16; i++) {
        if (gfx_palette_set(i, palette[i]) != CONS32_DEVICE_OK) {
            return false;
        }
    }
    return true;
}

static bool input(void)
{
    while (EventAvail()) {
        uint32_t e = GetEvent();
        uint32_t key = e & 65535u;
        if ((e >> 24) == 7 && (key == 'q' || key == 'Q')) {
            return false;
        }
        if ((e >> 24) == 1 && key >= 79 && key <= 82) {
            arrows[key - 79] = (e & 65536u) != 0;
        }
    }
    return true;
}

static int move(int pos, int delta, int limit)
{
    int next = pos + delta;
    return next < 0 ? 0 : next > limit ? limit : next;
}

static bool play(void)
{
    int x = 160 - art.side / 2;
    int y = 120 - art.side / 2;
    uint32_t side = 2 * art.side;
    uint32_t frame = 0;
    uint32_t start = TimeMs();
    while (input()) {
        uint32_t now = TimeMs();
        if (now - start >= 50u * art.ticks[frame]) {
            start = now;
            frame = (frame + 1) % art.frames;
        }
        x = move(x, arrows[0] - arrows[1], 320 - art.side);
        y = move(y, arrows[2] - arrows[3], 240 - art.side);
        if (gfx_fill(0, 0, 640, 480, 0) != CONS32_DEVICE_OK ||
            gfx_raster_copy(2 * x, 2 * y, (const uint8_t *)pixels[frame], side, side, side) != CONS32_DEVICE_OK ||
            gfx_present(NULL) != CONS32_DEVICE_OK) {
            return false;
        }
    }
    return true;
}

int main(int argc, char **argv)
{
    if (argc != 2 || !load(argv[1])) {
        Print("Save and export in PIXEL first. Try sprplay /WORK/HERO.SPR\n");
        return 1;
    }
    if (gfx_open(CONS32_GFX_BUFFERED_640, 0) != CONS32_DEVICE_OK) {
        return 2;
    }
    bool ok = setup() && play();
    return gfx_close() == CONS32_DEVICE_OK && ok ? 0 : 3;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
