/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "media.h"

#include <kernel.h>
#include <string.h>

typedef struct {
    Cons32SceneSprite sprite;
    bool replace, moved;
    uint8_t pixels[TILES_PER_SLOT * 32];
} Actor;

static Actor actors[SLOTS];

void sprites_reset(void)
{
    memset(actors, 0, sizeof actors);
}

static int hex_pixel(char c)
{
    if (digit(c)) {
        return c - '0';
    }
    c = upper(c);
    return c >= 'A' && c <= 'F' ? 10 + c - 'A' : -1;
}

static bool read_pixels(const char *path, uint8_t *pixels)
{
    char text[288];
    int size = FileRead(path, (uint8_t *)text, sizeof text);
    if (size < 0 || size > (int)sizeof text) {
        return false;
    }
    int i = 0;
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            if (i == size) {
                return false;
            }
            int colour = hex_pixel(text[i++]);
            if (colour < 0) {
                return false;
            }
            *pixels++ = colour;
        }
        if (i < size && text[i] == '\r') {
            i++;
        }
        if (i < size && text[i++] != '\n') {
            return false;
        }
    }
    return i == size;
}

// Tiles progress left to right. Each byte holds the left pixel in its low nibble.
static void pack(Actor *actor, const uint8_t *pixels, int scale)
{
    int side = 16 * scale;
    uint8_t *out = actor->pixels;
    for (int y = 0; y < side; y += 8) {
        for (int x = 0; x < side; x += 8) {
            for (int v = 0; v < 8; v++) {
                int row = (y + v) / scale * 16;
                for (int u = 0; u < 8; u += 2) {
                    *out++ =
                        pixels[row + (x + u) / scale] | (pixels[row + (x + u + 1) / scale] << 4);
                }
            }
        }
    }
}

static Actor *lookup(Parser *p, int slot, bool create)
{
    if ((unsigned)slot >= SLOTS) {
        fail(p, "Bad sprite slot");
        return NULL;
    }
    if (!create && !actors[slot].sprite.width) {
        fail(p, "No such sprite");
        return NULL;
    }
    return &actors[slot];
}

int sprite_coord(Parser *p, int slot, bool y)
{
    Actor *a = lookup(p, slot, false);
    if (!a) {
        return 0;
    }
    return y ? a->sprite.y : a->sprite.x;
}

void sprite_command(Parser *p)
{
    int slot = expression(p);
    Actor *a = lookup(p, slot, true);
    if (!a || !take(p, ',')) {
        fail(p, "Expected sprite file or OFF");
        return;
    }
    if (keyword(p, "OFF")) {
        if (finished(p)) {
            memset(a, 0, sizeof *a);
            a->replace = true;
        }
        return;
    }
    char path[MAX_INPUT + 1];
    string_expression(p, path);
    int scale = take(p, ',') ? expression(p) : 1;
    if (scale != 1 && scale != 2) {
        fail(p, "Expected sprite scale 1 or 2");
    }
    if (!finished(p)) {
        return;
    }
    uint8_t pixels[256];
    if (!read_pixels(path, pixels)) {
        fail(p, "Expected 16x16 PX file");
        return;
    }
    pack(a, pixels, scale);
    a->sprite.tile = slot * TILES_PER_SLOT;
    a->sprite.width = 2 * scale;
    a->sprite.height = 2 * scale;
    a->replace = true;
}

void position_command(Parser *p, bool relative)
{
    int slot = expression(p);
    int x = comma_value(p);
    int y = comma_value(p);
    Actor *a = lookup(p, slot, false);
    if (!finished(p)) {
        return;
    }
    if (relative) {
        x = (int)((unsigned)x + a->sprite.x);
        y = (int)((unsigned)y + a->sprite.y);
    }
    if (coordinate(p, x) && coordinate(p, y)) {
        a->sprite.x = x;
        a->sprite.y = y;
        a->moved = true;
    }
}

void sprites_restore(void)
{
    for (int i = 0; i < SLOTS; i++) {
        actors[i].replace = actors[i].sprite.width != 0;
    }
}

bool sprites_sync(CoreContext ctx, CoreResource tiles, SceneId scene)
{
    for (int i = 0; i < SLOTS; i++) {
        Actor *a = &actors[i];
        Cons32SceneSprite *s = &a->sprite;
        if (a->replace) {
            if (s->width &&
                core_upload(ctx, tiles, s->tile * 32, a->pixels, s->width * s->height * 32, NULL)) {
                return false;
            }
            if (scene_set_sprite(scene, i, s->width ? s : NULL)) {
                return false;
            }
        } else if (a->moved && scene_set_position(scene, i, s->x, s->y)) {
            return false;
        }
        a->replace = false;
        a->moved = false;
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
