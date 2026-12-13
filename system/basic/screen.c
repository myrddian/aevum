/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "media.h"

#include <cons32_draw.h>
#include <kernel.h>

typedef struct {
    int x, y, a, b, ink;
    bool line;
} Mark;

static CoreContext ctx;
static CoreView back, atlas;
static CoreResource tiles;
static SceneId scene;
static bool enabled;
static int ink, paper, backdrop;
static Mark marks[64];
static int count;

bool screen_active(void)
{
    return ctx != 0;
}

void screen_close(bool pause)
{
    if (ctx) {
        if (scene) {
            scene_detach(scene);
            scene = 0;
        }
        core_copper_disable(ctx);
        core_close(ctx);
        ctx = 0;
        GraphicsReturn();
    }
    if (!pause && enabled) {
        enabled = false;
        copper_reset();
        sprites_reset();
        count = 0;
    }
}

static bool bind_scene(void)
{
    if (scene && backdrop == paper) {
        return true;
    }
    if (scene && scene_detach(scene)) {
        return false;
    }
    scene = 0;
    SceneConfig cfg = {atlas, SLOTS * TILES_PER_SLOT, 0, SLOTS, paper, {{0}}};
    backdrop = paper;
    sprites_restore();
    return !scene_attach(ctx, &cfg, &scene);
}

void screen_restore(Parser *p)
{
    static const uint32_t colours[] = {0x000000, 0x1d2b53, 0x7e2553, 0x008751, 0xab5236, 0x5f574f,
                                       0xc2c3c7, 0xfff1e8, 0xff004d, 0xffa300, 0xffec27, 0x00e436,
                                       0x29adff, 0x83769c, 0xff77a8, 0xffccaa};
    if (!enabled) {
        return;
    }
    unsigned n = SLOTS * TILES_PER_SLOT;
    CoreSurface packed = {0, 64, n, 32, 4, CORE_INPUT, CORE_MANAGED, 0};
    if (core_open(CORE_640, 0, &ctx) || core_backbuffer(ctx, CORE_RASTER_BACK, &back) ||
        core_palette(ctx, 0, 0, colours, 16) || core_alloc(ctx, CORE_VRAM, n * 32, 0, &tiles) ||
        core_view(ctx, tiles, &packed, &atlas) || !copper_restore(ctx)) {
        fail(p, "Cannot open V2 screen");
        return;
    }
}

void screen_command(Parser *p)
{
    if (keyword(p, "OFF")) {
        if (finished(p)) {
            screen_close(false);
        }
        return;
    }
    int w = expression(p);
    int h = comma_value(p);
    if (w != WIDTH || h != HEIGHT || enabled) {
        fail(p, "Expected SCREEN 640,480 or SCREEN OFF");
    }
    if (finished(p)) {
        enabled = true;
        ink = 7;
        paper = 0;
        screen_restore(p);
    }
}

static bool render(CoreFrame *frame)
{
    if (scene_render(frame, back, scene)) {
        return false;
    }
    for (int i = 0; i < count; i++) {
        Mark *m = &marks[i];
        CoreRect box = {m->x, m->y, m->a, m->b};
        if (m->line ? draw_line(frame, back, m->x, m->y, m->a, m->b, m->ink, 0)
                    : draw_fill(frame, back, box, m->ink, 0)) {
            return false;
        }
    }
    return true;
}

static void flip(Parser *p)
{
    CoreFrame frame;
    CoreFence fence;
    if (!bind_scene() || !sprites_sync(ctx, tiles, scene) || core_begin(ctx, &frame)) {
        fail(p, "Cannot prepare frame");
    } else if (!render(&frame) || core_submit(&frame, &fence)) {
        core_discard(&frame);
        fail(p, "Cannot draw frame");
    } else if (core_wait(ctx, fence, CORE_PUBLISHED, 1000)) {
        fail(p, "Frame timeout");
    } else {
        count = 0;
    }
}

static void mark(Parser *p, bool line, bool dot)
{
    int x = expression(p);
    int y = comma_value(p);
    int a = dot ? 1 : comma_value(p);
    int b = dot ? 1 : comma_value(p);
    if (!coordinate(p, x) || !coordinate(p, y) || !coordinate(p, a) || !coordinate(p, b)) {
        return;
    }
    if (!line && (a <= 0 || b <= 0)) {
        fail(p, "Bad box size");
    } else if (count == 64) {
        fail(p, "Too many marks");
    } else if (finished(p)) {
        marks[count++] = (Mark){x, y, a, b, ink, line};
    }
}

static void colour(Parser *p, int *out)
{
    int n = expression(p);
    if ((unsigned)n >= 16) {
        fail(p, "Expected ink 0-15");
    } else if (finished(p)) {
        *out = n;
    }
}

void drawing_statement(Parser *p, MediaCommand command)
{
    if (command == FLIP) {
        if (finished(p)) {
            flip(p);
        }
    } else if (command == PAPER || command == INK) {
        colour(p, command == PAPER ? &paper : &ink);
    } else if (command == FILL) {
        if (keyword(p, "SCREEN") && finished(p)) {
            paper = ink;
            count = 0;
        } else {
            fail(p, "Expected FILL SCREEN");
        }
    } else if (command == PLOT || command == BOX || command == LINE) {
        mark(p, command == LINE, command == PLOT);
    } else {
        copper_statement(p, ctx, command);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
