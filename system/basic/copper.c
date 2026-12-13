/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "media.h"

#include <cons32_gfx_values.h>

#define MAX_MOVES 1023

typedef struct {
    uint32_t words[MAX_MOVES * 2];
    int count;
} DisplayList;

// Keep the committed list intact for CONT, even inside an unfinished block.
static DisplayList lists[2];
static int active;
static bool building;
static int previous, on_line;

void copper_reset(void)
{
    building = false;
    lists[active].count = 0;
}

bool copper_restore(CoreContext ctx)
{
    DisplayList *list = &lists[active];
    return !list->count || !core_copper_commit(ctx, list->words, list->count);
}

static void begin_list(void)
{
    building = true;
    previous = -1;
    on_line = 0;
    lists[1 - active].count = 0;
}

static void append(Parser *p, int y, int ink, unsigned colour)
{
    DisplayList *list = &lists[1 - active];
    if (!building) {
        fail(p, "Expected COPPER BEGIN");
    } else if ((unsigned)y >= HEIGHT || y < previous) {
        fail(p, "Bad Copper scanline");
    } else if ((unsigned)ink > 15 || colour > 0xffffff) {
        fail(p, "Bad Copper colour");
    } else if (list->count == MAX_MOVES || (y == previous && on_line == 8)) {
        fail(p, "Copper budget exceeded");
    } else {
        on_line = y == previous ? on_line + 1 : 1;
        previous = y;
        int i = list->count++ * 2;
        list->words[i] = CONS32_COPPER_MOVE(y, CONS32_COPPER_RASTER_RGB(ink));
        list->words[i + 1] = colour;
    }
}

static void commit(Parser *p, CoreContext ctx)
{
    DisplayList *list = &lists[1 - active];
    if (!building || !list->count) {
        fail(p, "Expected Copper moves");
    } else if (core_copper_commit(ctx, list->words, list->count)) {
        fail(p, "Cannot commit Copper");
    } else {
        active = 1 - active;
        building = false;
    }
}

static void copper_command(Parser *p, CoreContext ctx)
{
    if (keyword(p, "BEGIN") && finished(p) && !building) {
        begin_list();
    } else if (keyword(p, "END") && finished(p)) {
        commit(p, ctx);
    } else if (keyword(p, "OFF") && finished(p)) {
        if (core_copper_disable(ctx)) {
            fail(p, "Cannot disable Copper");
        } else {
            copper_reset();
        }
    } else {
        fail(p, "Bad COPPER command");
    }
}

static void at_line(Parser *p)
{
    if (!keyword(p, "LINE")) {
        fail(p, "Expected LINE");
        return;
    }
    int y = expression(p);
    if (!keyword(p, "INK")) {
        fail(p, "Expected INK");
        return;
    }
    int ink = expression(p);
    unsigned colour = comma_value(p);
    if (finished(p)) {
        append(p, y, ink, colour);
    }
}

// A six-segment colour wheel. Shift the origin by a band for each phase step.
static void rainbow(Parser *p, CoreContext ctx)
{
    int phase = peek(p) ? expression(p) % 96 : 0;
    if (building) {
        fail(p, "Unfinished Copper list");
    }
    if (!finished(p)) {
        return;
    }
    begin_list();
    for (int i = 0; i < 96; i++) {
        int hue = (i + phase + 96) % 96;
        int up = (hue % 16) * 16;
        int down = 255 - up;
        unsigned wheel[] = {0xff0000u + (up << 8), (down << 16) + 0xff00u, 0xff00u + up,
                            (down << 8) + 255u,    (up << 16) + 255u,      0xff0000u + down};
        append(p, i * 5, 0, wheel[hue / 16]);
    }
    commit(p, ctx);
}

void copper_statement(Parser *p, CoreContext ctx, MediaCommand command)
{
    if (command == COPPER) {
        copper_command(p, ctx);
    } else if (command == AT_LINE) {
        at_line(p);
    } else {
        rainbow(p, ctx);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
