/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <stdlib.h>

#include "drawlist.h"
#include "protocol.h"
#include "software_font.h"

/* The surface probe (tests/integration/gui/surface.py). It checks what the desktop refuses, then shows
 * the picture its lists make, run by its own dl_run and presented, and prints SURF REF. Each later
 * character is an order: d sends the lists, t frees and loads the surface in the middle of a step, q
 * closes. Each prints SURF and its result. The test compares the screens. "leak" and "trap" load all a
 * window may have and then exit, or fault, without closing it. "big" holds the most bytes a window may
 * and draws from them twice a second. */
#define W 192
#define H 160
#define SHAPES_H 112 /* the rows below hold the stock icons, which the probe cannot draw itself */
#define IMAGE_W 45
#define IMAGE_H 40
#define KEY 0
#define WORDS 256
#define STALE 77777

static GuiWindow window;
static uint8_t expected[W * H], image[IMAGE_W * IMAGE_H];
static uint32_t words[WORDS];
static int32_t surface;
static GuiSurfaceInfo icons;

static void image_make(uint8_t base)
{
    for (int32_t i = 0; i < IMAGE_W * IMAGE_H; i++) {
        int32_t x = i % IMAGE_W, y = i / IMAGE_W;
        image[i] = (x / 5 + y / 5) % 3 ? (uint8_t)(base + (x + 2 * y) % 13) : KEY;
    }
}

static int32_t load(void)
{
    return gui_surface_load(&window, image, IMAGE_W, IMAGE_W, IMAGE_H);
}

static bool shapes(DlList *l)
{
    const int32_t up[6] = {70, 50, 90, 6, 118, 40}, off[6] = {-20, 100, 30, 80, 12, 130};
    const uint8_t text[3] = {'G', 'D', 'I'}, styles[3] = {1, 1, 1};
    return dl_fill(l, 0, 0, W, SHAPES_H, 6) && dl_style(l, 1, 15, 4) && dl_text(l, 20, 20, text, styles, 3) &&
           dl_line(l, 5, 3, 60, 40, 10) && dl_line(l, 60, 8, 12, 47, 11) && dl_line(l, 30, 2, 24, 60, 12) &&
           dl_line(l, -40, -9, 80, 70, 13) && dl_line(l, 4, 58, 62, 58, 14) &&
           dl_shape(l, DL_FRAME, 2, 2, 62, 60, 9) && dl_triangle(l, up, 30) && dl_triangle(l, off, 31) &&
           dl_shape(l, DL_DISC, 124, 4, 31, 45, 32) && dl_shape(l, DL_ELLIPSE, 120, 2, 60, 49, 33) &&
           dl_text(l, 130, 18, text, styles, 3) && dl_clip(l, 150, 30, 30, 50) &&
           dl_line(l, 140, 20, 190, 90, 34) && dl_shape(l, DL_DISC, 140, 40, 50, 60, 35) &&
           dl_shape(l, DL_ELLIPSE, 145, 45, 40, 40, 36) && dl_clip(l, 0, 0, W, SHAPES_H);
}

static bool images(DlList *l)
{
    const int32_t all[4] = {0, 0, IMAGE_W, IMAGE_H}, part[4] = {7, 5, 22, 17}, over[4] = {-6, 30, 60, 60};
    return dl_surface(l, surface, all, 50, 64, -1) && dl_surface(l, surface, all, 58, 70, KEY) &&
           dl_surface(l, surface, part, 101, 61, KEY) && dl_surface(l, surface, over, 99, 82, -1) &&
           dl_surface(l, STALE, all, 0, 0, -1) && dl_clip(l, 131, 93, 9, 11) &&
           dl_surface(l, surface, all, 120, 80, -1) && dl_clip(l, 0, 0, W, SHAPES_H) &&
           dl_copy(l, 60, 72, 20, 20, 160, 90);
}

/* Icon 2, then as it looks disabled, then icon 3 cut on the left and at the top by 5 and 3. */
static bool stock(DlList *l)
{
    const int32_t whole[4] = {0, 32, 16, 16}, disabled[4] = {16, 32, 16, 16}, cut[4] = {5, 51, 11, 13};
    return dl_clip(l, 0, 0, W, H) && dl_fill(l, 0, SHAPES_H, W, H - SHAPES_H, 6) &&
           dl_surface(l, icons.surface, whole, 8, 120, (int32_t)icons.key) &&
           dl_surface(l, icons.surface, disabled, 32, 120, (int32_t)icons.key) &&
           dl_surface(l, icons.surface, cut, 61, 123, (int32_t)icons.key);
}

static int32_t draw(void)
{
    DlList l = {words, WORDS, 0};
    return shapes(&l) && images(&l) && stock(&l) ? gui_draw(&window, l.words, l.count, false) : -100;
}

static bool reference(void)
{
    const DlSurface table[1] = {{surface, 1, image, IMAGE_W, IMAGE_H, IMAGE_W}};
    DlTarget t = {expected, W, H, 0, software_font(), 0, table, 1, 1};
    DlList l = {words, WORDS, 0};
    int32_t bounds[4];
    if (!shapes(&l) || !images(&l) || dl_run(&t, l.words, l.count, bounds)) {
        return false;
    }
    memcpy(gui_pixels(&window), expected, W * H);
    return gui_present_rect(&window, 0, 0, W, H) == 0;
}

/* The reply to a load of a range of 4096 bytes, of which bytes are named, as w x h, of the kind given, for window handle. */
static int32_t raw(int32_t handle, uint32_t kind, int32_t w, int32_t h, uint32_t bytes)
{
    int32_t range = ShmCreate(4096);
    if (range < 0 || !ShmMap(range, 0, 4096)) {
        return -100;
    }
    GuiSurfaceLoad request = {handle, kind, {range, 0, bytes}, w, h};
    KMessage msg = {0};
    msg.type = GUI_SURFACE_LOAD;
    msg.size = sizeof request;
    memcpy(msg.data, &request, sizeof request);
    int32_t result = MsgSend(window.service, &msg, &msg);
    ShmClose(range);
    return result ? -100 : (int32_t)msg.type;
}

static int32_t refusals(void)
{
    GuiSurfaceInfo info;
    if (gui_surface_load(&window, image, 4, 0, 4) != KERR_INVALID ||
        gui_surface_load(&window, image, 2000, 1025, 1) != KERR_INVALID ||
        gui_surface_load(&window, image, 3, 4, 4) != KERR_INVALID) {
        return 1;
    }
    if (raw(window.handle + 1000, GUI_KIND_PIXMAP, 4, 4, 16) != KERR_NOT_FOUND) {
        return 2;
    }
    if (raw(window.handle, 2, 4, 4, 16) != KERR_INVALID || raw(window.handle, GUI_KIND_PIXMAP, 4, 5, 16) != KERR_INVALID ||
        raw(window.handle, GUI_KIND_PIXMAP, 5, 2, 10) != KERR_INVALID ||
        raw(window.handle, GUI_KIND_PIXMAP, 65536, 65536, 0) != KERR_INVALID ||
        raw(window.handle, GUI_KIND_PIXMAP, -4, -4, 16) != KERR_INVALID ||
        raw(window.handle, GUI_KIND_PIXMAP, 512, 512, 512 * 512) != KERR_INVALID) {
        return 3;
    }
    if (gui_surface_stock(&window, 5, &info) != KERR_INVALID || gui_surface_free(&window, icons.surface) != KERR_NOT_FOUND ||
        gui_surface_free(&window, STALE) != KERR_NOT_FOUND || gui_surface_free(&window, 0) != KERR_NOT_FOUND) {
        return 4;
    }
    if (gui_surface_stock(&window, GUI_STOCK_OBJECTS, &info) || info.width != 448 || info.height != 48 ||
        info.key != 255 || info.count != 8 || info.surface == icons.surface ||
        gui_surface_free(&window, info.surface) != KERR_NOT_FOUND) {
        return 6;
    }
    if (gui_surface_file(&window, "/SYS/ICONS/NONE", 0, 16, 16) >= 0 ||
        gui_surface_file(&window, "/SYS/ICONS/TOOLBAR.ICN", 0xfffffff0u, 16, 16) != KERR_INVALID ||
        gui_surface_file(&window, "/SYS/ICONS/TOOLBAR.ICN", 4, 16, 1024) != KERR_INVALID) {
        return 5;
    }
    return 0;
}

/* With one surface held: as many more as fit, the next refused, then all of those freed. */
static int32_t limits(void)
{
    int32_t held[GUI_SURFACES];
    for (int32_t i = 1; i < GUI_SURFACES; i++) {
        held[i] = i == 1 ? gui_surface_file(&window, "/SYS/ICONS/TOOLBAR.ICN", 4, 16, 64) : load();
        if (held[i] <= 0 || held[i] == surface) {
            return 10 + i;
        }
    }
    if (load() != KERR_NO_SPACE) {
        return 20;
    }
    for (int32_t i = 1; i < GUI_SURFACES; i++) {
        if (gui_surface_free(&window, held[i]) != 0 || gui_surface_free(&window, held[i]) != KERR_NOT_FOUND) {
            return 21;
        }
    }
    int32_t again = load();
    for (int32_t i = 1; i < GUI_SURFACES; i++) {
        if (again == held[i]) {
            return 22;
        }
    }
    return again > 0 && gui_surface_free(&window, again) == 0 ? 0 : 23;
}

/* One step of three lists: the picture, then a surface that is freed once drawn, with another loaded in
 * its place, then the picture again from the new one. It must end as d draws it. */
static int32_t turnover(void)
{
    DlList l = {words, WORDS, 0};
    int32_t old = surface;
    if (!shapes(&l) || !images(&l) || gui_draw(&window, l.words, l.count, true) || gui_surface_free(&window, old)) {
        return 30;
    }
    surface = load();
    return surface > 0 && surface != old ? draw() : 31;
}

static int32_t order(void)
{
    while (!KeyAvail()) {
        TaskSleep(10);
    }
    return GetChar();
}

static int fill_and_leave(bool fault)
{
    for (int32_t i = 0; i < GUI_SURFACES; i++) {
        if (load() <= 0) {
            Print("SURF FULL %d\n", i);
            return 1;
        }
    }
    Print("SURF LEFT\n");
    if (fault) {
        *(volatile uint32_t *)4 = 1;
    }
    TaskExit(0);
    return 0;
}

/* The most bytes a window may hold. Drawing them puts them in video memory. */
static int big(void)
{
    const int32_t part[4] = {500, 500, W, H};
    uint8_t *pixels = malloc(1024 * 1024);
    if (!pixels) {
        return 1;
    }
    for (int32_t i = 0; i < 1024 + 97; i++) {
        pixels[i] = (uint8_t)(16 + i % 97);
    }
    for (int32_t y = 1023; y >= 0; y--) {
        memmove(pixels + y * 1024, pixels + y % 97, 1024);
    }
    surface = gui_surface_load(&window, pixels, 1024, 1024, 1024);
    int32_t more = gui_surface_load(&window, pixels, 1024, 4, 1);
    free(pixels);
    if (surface <= 0 || more != KERR_NO_SPACE) {
        return 2;
    }
    while (gui_pixels(&window)) {
        DlList l = {words, WORDS, 0};
        dl_fill(&l, 0, 0, W, H, 1);
        dl_surface(&l, surface, part, 0, 0, -1);
        gui_draw(&window, l.words, l.count, false);
        TaskSleep(500);
    }
    return gui_close(&window);
}

int main(int argc, char **argv)
{
    image_make(40);
    if (gui_open(&window, "Surf", W, H)) {
        return 1;
    }
    if (argc > 1) {
        return argv[1][0] == 'b' ? big() : fill_and_leave(argv[1][0] == 't');
    }
    int32_t found = gui_surface_stock(&window, GUI_STOCK_ICONS, &icons);
    surface = load();
    Print("SURF CHECKS %d %d %d %d %d\n", found, (int32_t)icons.count, surface > 0, refusals(), limits());
    if (!reference()) {
        return 2;
    }
    Print("SURF REF\n");
    for (int32_t c = order(); c != 'q'; c = order()) {
        Print("SURF %c %d\n", c, c == 't' ? turnover() : draw());
    }
    return gui_close(&window);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
