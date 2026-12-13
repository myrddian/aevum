/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "execution.h"

#include <cons32.h>
#include <cons32_draw.h>
#include <cons32_pp.h>
#include <cons32_text.h>
#include <kernel.h>
#include <string.h>

#define RAYS 24
#define HEIGHT 291
#define RUNS 14
#define OK(call) ((call) == CONS32_DEVICE_OK)
#define TRY(call)                                                                                  \
    do {                                                                                           \
        if (!OK(call)) {                                                                           \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

static CoreContext ctx;
static CoreView screen, camera;
static CoreFrame frame;
static CoreBinding walls;
static CoreResource rays;
static TextRun labels[RUNS];
static uint32_t used;

/* The Lisp projection supplies one half-height and one shade per 16-pixel
 * column. ROWTAB supplies distance from the horizon and sky/floor colour.
 * The first OUT paints the background, the second only the visible wall. */
static bool projector(void)
{
    static uint32_t scan[HEIGHT][2];
    for (int y = 0; y < HEIGHT; y++) {
        scan[y][0] = y < 146 ? 145 - y : y - 146;
        scan[y][1] = y < 112 ? 24 : y < 146 ? 25 : y < 188 ? 28 : y < 230 ? 29 : 27;
    }
    CoreResource table;
    CoreView rows, heights, shades;
    CoreSurface row = {0, 8, HEIGHT, 8, 8, CORE_INPUT, CORE_MANAGED, 0};
    CoreSurface strip = {0, RAYS, 1, RAYS, 8, CORE_INPUT, CORE_MANAGED, 0};
    uint32_t done;
    TRY(core_alloc(ctx, CORE_VRAM, sizeof(scan), 0, &table));
    TRY(core_upload(ctx, table, 0, (const uint8_t *)scan, sizeof(scan), &done));
    TRY(core_view(ctx, table, &row, &rows));
    TRY(core_alloc(ctx, CORE_VRAM, 2 * RAYS, 0, &rays));
    TRY(core_view(ctx, rays, &strip, &heights));
    strip.offset = RAYS;
    TRY(core_view(ctx, rays, &strip, &shades));
    PPProgram p;
    CoreProgram program;
    pp_begin(&p);
    pp_emit(&p, pp_tex_aff(0, 1), pp_alu_i(PP_LDU, 2, 0, 1));
    pp_emit(&p, pp_tex_aff(1, 2), pp_out(2));
    pp_emit(&p, pp_nop(), pp_alu_i(PP_LDU, 3, 0, 0));
    pp_emit(&p, pp_nop(), pp_alu_r(PP_CMPLT, 0, 3, 0));
    pp_emit(&p, pp_nop(), pp_out(1));
    TRY(pp_end(&p));
    TRY(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &program));
    TRY(core_bind(ctx, program, &walls));
    TRY(core_bind_surface(ctx, walls, 1, heights));
    TRY(core_bind_surface(ctx, walls, 2, shades));
    TRY(core_bind_uniform(ctx, walls, 18, 65536 / 16));
    TRY(core_bind_uniform(ctx, walls, 21, 0));
    TRY(core_bind_rows(ctx, walls, rows, 0, 2));
    return true;
}

static bool open_view(LispWorld *world, LispValue colors)
{
    const LispValue *palette = lisp_object(world, colors, LISP_VECTOR);
    uint32_t rgb[36];
    if (!palette || palette[0] != 36) {
        return false;
    }
    for (int i = 0; i < 36; i++) {
        if ((palette[i + 1] & 3u) || (uint32_t)lisp_number(palette[i + 1]) > 0xffffffu) {
            return false;
        }
        rgb[i] = lisp_number(palette[i + 1]);
    }
    CoreRect region = {29, 66, 384, HEIGHT};
    TextFont font;
    if (!OK(core_open(CORE_640, 0, &ctx))) {
        /* A failed bind can leave the newly acquired loan with this task. */
        (void)GraphicsReturn();
        return false;
    }
    TRY(core_backbuffer(ctx, CORE_RASTER_BACK, &screen));
    TRY(core_subview(ctx, screen, region, &camera));
    TRY(core_palette(ctx, 0, 16, rgb, 36));
    TRY(text_open(ctx, NULL, RUNS, &font));
    for (int i = 0; i < RUNS; i++) {
        TRY(text_reserve(font, 72, &labels[i]));
    }
    return projector();
}

static bool box(int x, int y, int w, int h, int ink)
{
    CoreRect area = {x, y, w, h};
    return OK(draw_fill(&frame, screen, area, ink, 0));
}

static bool label(int x, int y, const char *s, int color)
{
    CoreInk ink = {color, 0, 0, 0};
    if (used >= RUNS) {
        return false;
    }
    TextRun run = labels[used++];
    TRY(text_set(run, (const uint8_t *)s, strlen(s)));
    return OK(text_draw(&frame, screen, run, x, y, ink));
}

static bool number(int y, const char *prefix, int value, int total, int ink)
{
    char text[32];
    strcpy(text, prefix);
    int n = strlen(text);
    for (;;) {
        if (value >= 10) {
            text[n++] = '0' + value / 10;
        }
        text[n++] = '0' + value % 10;
        if (total < 0) {
            break;
        }
        text[n++] = '/';
        value = total;
        total = -1;
    }
    text[n] = 0;
    return label(451, y, text, ink);
}

static bool cell(int at, int margin, int ink)
{
    int width = 8 - 2 * margin;
    return box(451 + at % 17 * 8 + margin, 114 + at / 17 * 8 + margin, width, width, ink);
}

static bool map(LispWorld *world, LispValue runs)
{
    const LispValue *v = lisp_object(world, runs, LISP_VECTOR);
    if (!v || v[0] > 187 || !box(449, 112, 140, 92, 18)) {
        return false;
    }
    for (uint32_t i = 1; i <= v[0]; i++) {
        const LispValue *r = lisp_object(world, v[i], LISP_VECTOR);
        if (!r || r[0] != 3 || ((r[1] | r[2] | r[3]) & 3u)) {
            return false;
        }
        int x = lisp_number(r[1]), y = lisp_number(r[2]), w = lisp_number(r[3]);
        if (x < 0 || y < 0 || y >= 11 || w < 1 || x > 17 - w ||
            !box(451 + x * 8, 114 + y * 8, w * 8, 8, 16)) {
            return false;
        }
    }
    return cell(18, 1, 35) && cell(168, 1, 22);
}

static bool layout(LispWorld *world, LispValue info)
{
    const LispValue *v = lisp_object(world, info, LISP_VECTOR);
    if (!v || v[0] != 4 || ((v[1] | v[2]) & 3u)) {
        return false;
    }
    const LispValue *s = lisp_object(world, v[3], LISP_STRING);
    int generation = lisp_number(v[1]), solved = lisp_number(v[2]);
    if (!s || generation < 0 || generation > 99 || solved < 0 || solved > 8) {
        return false;
    }
    if (!box(0, 0, 640, 480, 16) || !box(22, 59, 398, 306, 18) || !box(432, 59, 185, 306, 17) ||
        !box(22, 382, 595, 74, 17) || !box(22, 382, 4, 74, 22) ||
        !label(24, 21, "MAZE EVOLUTION", 21) || !label(448, 21, "RECORDED RUN", 22) ||
        !label(24, 40, "SPACE PLAY/PAUSE   R RESTART   Q QUIT", 20) ||
        !label(451, 76, "MAZE MAP", 21) || !map(world, v[4]) ||
        !number(219, "GENERATION ", generation, -1, 21) || !number(244, "SOLVED ", solved, 8, 22) ||
        !label(28, 392, "EVOLVED MOVE PROGRAM", 22)) {
        return false;
    }
    for (int i = 0; i < 8; i++) {
        if (!box(451 + i * 12, 266, 9, 5, i < solved ? 22 : 18)) {
            return false;
        }
    }
    for (uint32_t start = 0; start < 144 && start < s[0]; start += 72) {
        char line[73];
        uint32_t n = 0;
        while (n < 72 && start + n < s[0]) {
            line[n] = (char)s[1 + start + n];
            n++;
        }
        line[n] = 0;
        if (!label(28, start ? 433 : 414, line, 21)) {
            return false;
        }
    }
    return true;
}

static bool outline(int x, int y, int w, int h, int ink)
{
    return box(x, y, w, 1, ink) && box(x, y + h - 1, w, 1, ink) && box(x, y, 1, h, ink) &&
           box(x + w - 1, y, 1, h, ink);
}

static bool overlay(bool goal)
{
    if (goal) {
        return outline(141, 144, 160, 136, 22) && outline(151, 154, 140, 116, 50) &&
               label(176, 204, "GOAL REACHED", 21);
    }
    return box(211, 212, 7, 1, 22) && box(225, 212, 7, 1, 22) && box(221, 201, 1, 7, 22) &&
           box(221, 216, 1, 7, 22);
}

static bool picture(LispWorld *world, const LispValue *args)
{
    const LispValue *data = lisp_object(world, args[0], LISP_STRING);
    const LispValue *path = lisp_object(world, args[1], LISP_VECTOR);
    if (!data || data[0] != 48 || !path || !path[0] || path[0] > 65 || ((args[2] | args[3]) & 3u)) {
        return false;
    }
    uint32_t old = lisp_number(args[2]), step = lisp_number(args[3]);
    if (old > step || step >= path[0]) {
        return false;
    }
    uint32_t packed[2 * RAYS / 4], done;
    uint8_t *columns = (uint8_t *)packed;
    for (int i = 0; i < RAYS; i++) {
        uint32_t h = data[1 + 2 * i] - 'A', shade = data[2 + 2 * i] - 'A';
        if (h > 36 || shade > 17) {
            return false;
        }
        columns[i] = h * 4;
        columns[RAYS + i] = 32 + shade;
    }
    TRY(core_upload(ctx, rays, 0, columns, sizeof(packed), &done));
    TRY(core_begin(ctx, &frame));
    used = 0;
    if (!step && !layout(world, args[4])) {
        return false;
    }
    CoreRect area = {0, 0, 384, HEIGHT};
    TRY(core_begin_bands(&frame, camera, 0));
    TRY(core_draw(&frame, walls, area));
    TRY(core_end_bands(&frame));
    for (uint32_t i = old; i <= step; i++) {
        uint32_t at = lisp_number(path[1 + i]);
        int ink = i == step ? 22 : at == 18 ? 35 : 31;
        if ((path[1 + i] & 3u) || at >= 187 || !cell(at, i == step ? 1 : 2, ink)) {
            return false;
        }
    }
    bool goal = lisp_number(path[step + 1]) == 168;
    if (!overlay(goal) || !box(449, 286, 154, 58, 17) ||
        !number(288, "MOVE ", step, path[0] - 1, 21) ||
        (step + 1 == path[0] && !label(451, 310, goal ? "GOAL REACHED" : "TIME LIMIT", 22))) {
        return false;
    }
    CoreFence fence;
    TRY(core_submit(&frame, &fence));
    return OK(core_wait(ctx, fence, CORE_PUBLISHED, 2000));
}

static bool close_view(void)
{
    if (ctx) {
        TRY(core_close(ctx));
        ctx = 0;
        (void)GraphicsReturn();
    }
    return true;
}

LispValue maze_view(LispWorld *world, const char *name, LispValue args)
{
    (void)name;
    LispValue v[5];
    uint32_t count = 0;
    while (count < 5 && lisp_take(world, &args, &v[count])) {
        count++;
    }
    if (args == LISP_NIL && !count) {
        return close_view() ? LISP_TRUE : lisp_error(world, "device-error: maze close failed");
    }
    if (args == LISP_NIL && count == 1 && !ctx) {
        if (!(*CONS32_IRQ_ENABLE & (1u << 8)) ||
            !(*CONS32_SYSTEM_FEATURES & CONS32_FEATURE_GRAPHICS_V2) || GraphicsOwned()) {
            return LISP_NIL;
        }
        if (open_view(world, v[0])) {
            return LISP_TRUE;
        }
    } else if (args == LISP_NIL && count == 5 && ctx && picture(world, v)) {
        return LISP_TRUE;
    }
    (void)close_view();
    return lisp_error(world, "device-error: invalid maze view or failed presentation");
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
