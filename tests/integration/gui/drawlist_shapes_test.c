/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Lines, shapes and surfaces of the drawlist library on the host. A line must be the pixels the
// graphics device draws, here from its stepping rule; every other shape is checked for what makes it
// that shape, and all of them for what the clip leaves.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../system/drawlist/drawlist.h"

#define W 64
#define H 48

static uint8_t pixels[W * H], want[W * H];
static uint32_t words[256];
static int failures;

static void expect(bool ok, const char *name)
{
    if (!ok) {
        printf("FAIL %s\n", name);
        failures++;
    }
}

static DlTarget target(void)
{
    DlTarget t;
    memset(&t, 0, sizeof t);
    t.pixels = pixels;
    t.stride = W;
    t.height = H;
    memset(pixels, 0, sizeof pixels);
    return t;
}

static int count(uint8_t index)
{
    int n = 0;
    for (int i = 0; i < W * H; i++) {
        n += pixels[i] == index;
    }
    return n;
}

static void device_line(const int *p, const int *clip)
{
    int dx = abs(p[2] - p[0]), dy = abs(p[3] - p[1]), major = dx > dy ? dx : dy;
    for (int i = 0; i <= major; i++) {
        int a = major ? (i * dx + (major - (p[2] < p[0])) / 2) / major : 0;
        int b = major ? (i * dy + (major - (p[3] < p[1])) / 2) / major : 0;
        int x = p[2] < p[0] ? p[0] - a : p[0] + a, y = p[3] < p[1] ? p[1] - b : p[1] + b;
        if (x >= clip[0] && y >= clip[1] && x < clip[0] + clip[2] && y < clip[1] + clip[3]) {
            want[y * W + x] = 9;
        }
    }
}

static void lines_are_the_devices(void)
{
    static const int clips[2][4] = {{0, 0, W, H}, {11, 7, 30, 19}};
    int bad = 0;
    srand(1);
    for (int n = 0; n < 20000; n++) {
        const int *clip = clips[n & 1];
        int p[4] = {rand() % 160 - 48, rand() % 120 - 36, rand() % 160 - 48, rand() % 120 - 36};
        DlList l = {words, 256, 0};
        DlTarget t = target();
        int32_t b[4];
        memset(want, 0, sizeof want);
        device_line(p, clip);
        dl_clip(&l, clip[0], clip[1], clip[2], clip[3]);
        dl_line(&l, p[0], p[1], p[2], p[3], 9);
        bad += dl_run(&t, words, l.count, b) != 0 || memcmp(pixels, want, sizeof want) != 0;
    }
    expect(bad == 0, "lines_are_the_devices");
}

/* The furthest points a line can have, whose products need all 32 bits. */
static void line_extremes(void)
{
    DlList l = {words, 256, 0};
    DlTarget t = target();
    int32_t b[4];
    dl_line(&l, -32768, -32768, 32767, 32767, 1);
    dl_line(&l, 32767, 10, -32768, 10, 2);
    expect(dl_run(&t, words, l.count, b) == 0 && count(1) == H - 1 && count(2) == W, "line_extremes");
    l.count = 0;
    dl_line(&l, 0, 0, 32768, 0, 1);
    expect(dl_run(&t, words, l.count, b) == DL_INVALID, "line past 16 bits");
}

/* Every row and column of the box is touched, each row is the same from both sides, and an outline's
 * pixels are all pixels of the disc. */
static void ellipse(int w, int h)
{
    static uint8_t disc[W * H];
    int32_t b[4];
    bool ok = true;
    DlList l = {words, 256, 0};
    DlTarget t = target();
    dl_shape(&l, DL_DISC, 3, 2, w, h, 5);
    ok = dl_run(&t, words, l.count, b) == 0 && b[0] == 3 && b[1] == 2 && b[2] == w && b[3] == h;
    memcpy(disc, pixels, sizeof disc);
    t = target();
    l.count = 0;
    dl_shape(&l, DL_ELLIPSE, 3, 2, w, h, 5);
    ok = ok && dl_run(&t, words, l.count, b) == 0 && b[2] == w && b[3] == h;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            int at = y * W + x;
            bool inside = x >= 3 && x < 3 + w && y >= 2 && y < 2 + h;
            ok = ok && (inside || !disc[at]) && (!pixels[at] || disc[at]);
            if (inside) {
                ok = ok && disc[at] == disc[y * W + 5 + w - x] && disc[at] == disc[(3 + h - y) * W + x];
                ok = ok && pixels[at] == pixels[y * W + 5 + w - x] && pixels[at] == pixels[(3 + h - y) * W + x];
                /* The disc's edge, from left and right, is the outline's. */
                ok = ok && (!disc[at] || disc[at - 1] || pixels[at]);
            }
        }
    }
    if (!ok) {
        printf("%d x %d: ", w, h);
    }
    expect(ok, "ellipse");
}

static void frame_and_triangle(void)
{
    DlList l = {words, 256, 0};
    DlTarget t = target();
    int32_t b[4];
    const int32_t points[6] = {10, 30, 40, 5, 50, 44};
    dl_shape(&l, DL_FRAME, 4, 4, 20, 9, 7);
    dl_shape(&l, DL_FRAME, 30, 4, 1, 1, 8);
    dl_shape(&l, DL_FRAME, 40, 4, 0, 9, 8);
    expect(dl_run(&t, words, l.count, b) == 0 && count(7) == 2 * 20 + 2 * 7 && count(8) == 1, "frame");
    /* A triangle is solid between its edges, and drawing the edges again changes nothing. */
    l.count = 0;
    t = target();
    dl_triangle(&l, points, 3);
    dl_run(&t, words, l.count, b);
    memcpy(want, pixels, sizeof want);
    for (int i = 0; i < 6; i += 2) {
        dl_line(&l, points[i], points[i + 1], points[(i + 2) % 6], points[(i + 3) % 6], 3);
    }
    expect(dl_run(&t, words, l.count, b) == 0 && memcmp(want, pixels, sizeof want) == 0, "triangle edges");
    /* Twice its area is 1420; the edges add about half their lengths. */
    expect(count(3) > 710 && count(3) < 710 + 80, "triangle area");
}

/* The rectangles of a shape do not overlap: a desktop may run them in any order. */
static void shapes_are_disjoint(void)
{
    static const uint32_t ops[3] = {DL_FRAME, DL_ELLIPSE, DL_DISC};
    const int32_t clip[4] = {0, 0, W, H};
    bool ok = true;
    for (int i = 0; i < 3; i++) {
        DlList l = {words, 256, 0};
        DlShape s;
        int32_t r[4];
        memset(want, 0, sizeof want);
        dl_shape(&l, ops[i], -5, 3, 50, 41, 1);
        dl_shape_begin(&s, words, clip);
        while (dl_shape_next(&s, r)) {
            ok = ok && r[0] >= 0 && r[1] >= 0 && r[2] > 0 && r[3] > 0 && r[0] + r[2] <= W && r[1] + r[3] <= H;
            for (int at = 0; ok && at < r[2] * r[3]; at++) {
                ok = !want[(r[1] + at / r[2]) * W + r[0] + at % r[2]]++;
            }
        }
    }
    expect(ok, "shapes_are_disjoint");
}

static void surfaces(void)
{
    static uint8_t image[12 * 10];
    const DlSurface table[3] = {{0, 0, 0, 0, 0, 0}, {33, 7, image, 10, 10, 12}, {34, 0, image, 10, 10, 12}};
    const int32_t whole[4] = {-2, -2, 20, 20};
    DlList l = {words, 256, 0};
    int32_t b[4];
    for (int i = 0; i < 120; i++) {
        image[i] = i % 12 > 9 ? 200 : (uint8_t)(i % 3 + 1);
    }
    DlTarget t = target();
    t.surfaces = table;
    t.surface_count = 3;
    t.owner = 7;
    dl_surface(&l, 33, whole, 20, 20, 2);
    expect(dl_run(&t, words, l.count, b) == 0 && b[0] == 22 && b[1] == 22 && b[2] == 10 && b[3] == 10, "surface bounds");
    bool ok = count(200) == 0 && count(2) == 0;
    for (int y = 0; y < 10; y++) {
        for (int x = 0; x < 10; x++) {
            uint8_t p = image[y * 12 + x];
            ok = ok && pixels[(22 + y) * W + 22 + x] == (p == 2 ? 0 : p);
        }
    }
    expect(ok, "surface pixels");
    t.owner = 8;
    memset(pixels, 0, sizeof pixels);
    dl_run(&t, words, l.count, b);
    expect(count(0) == W * H && b[2] == 0, "another client's surface");
    words[1] = 34;
    words[8] = DL_OPAQUE;
    dl_run(&t, words, l.count, b);
    expect(count(0) == W * H - 100, "a shared surface, opaque");
    words[1] = 35;
    expect(dl_run(&t, words, l.count, b) == 0 && b[2] == 0, "a surface that is not there");
    words[1] = 0;
    expect(dl_run(&t, words, l.count, b) == DL_INVALID, "surface 0");
}

static void malformed(void)
{
    DlList l = {words, 256, 0};
    DlTarget t = target();
    const int32_t from[4] = {0, 0, 4, 4};
    dl_shape(&l, DL_DISC, 0, 0, DL_SHAPE_MAX, DL_SHAPE_MAX, 1);
    expect(dl_check(&t, words, l.count) == 0, "largest disc");
    words[3]++;
    expect(dl_check(&t, words, l.count) == DL_INVALID, "disc too wide");
    l.count = 0;
    dl_surface(&l, 5, from, 0, 0, 3);
    expect(dl_check(&t, words, l.count) == 0, "surface shape");
    words[8] = 256;
    expect(dl_check(&t, words, l.count) == DL_INVALID, "surface key");
    words[8] = 3;
    words[0] = DL_SURFACE | 8u << 16;
    expect(dl_check(&t, words, 8) == DL_INVALID, "surface too short");
    words[0] = 14u | 6u << 16;
    expect(dl_check(&t, words, 6) == DL_INVALID, "no such command");
}

int main(void)
{
    lines_are_the_devices();
    line_extremes();
    for (int w = 1; w <= 40; w++) {
        for (int h = 1; h <= 40; h++) {
            ellipse(w, h);
        }
    }
    frame_and_triangle();
    shapes_are_disjoint();
    surfaces();
    malformed();
    if (failures == 0) {
        printf("drawlist shape tests passed\n");
    }
    return failures != 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
