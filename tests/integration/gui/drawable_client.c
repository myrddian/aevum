/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <stdlib.h>

#include "../../../build/font8x16_smooth.h"
#include "drawlist.h"
#include "protocol.h"
#include "software_font.h"

/* The probe of windows without images (tests/integration/gui/drawable.py). It checks what the desktop
 * and LIBGUI refuse for one, and then each character is an order: d draws the picture, c fills one
 * corner alone in a window just resized, r resizes and draws many times without a pause and ends at the
 * big size, s resizes to the small size, b back to the big one, p takes
 * images and presents the same picture made by its own dl_run, l draws it with a list again and q
 * closes. Each prints DRAW and its result. It answers GUI_EVENT_EXPOSE with the picture and counts it.
 * "leak" and "trap" exit, or fault, with the window open. */
#define W 192
#define H 160
#define SMALL_W 160
#define SMALL_H 128
#define WORDS 128
#define CORNER 24
#define BURST 40

static GuiWindow window;
static uint32_t words[WORDS];
static int32_t exposed;

/* Text in both fonts within a run, at the left edge, across the right and top ones and in a clip. */
static bool picture(DlList *l)
{
    const uint8_t text[8] = {'M', 'i', 'x', 'e', 'd', 'f', 'o', 'n'}, styles[8] = {1, 2, 1, 2, 2, 1, 1, 2};
    int32_t w = window.width, h = window.height;
    return dl_fill(l, 0, 0, w, h, 6) && dl_style(l, 1, 15, 4) && dl_style(l, 2 | DL_STYLE_SMOOTH, 15, 4) &&
           dl_text(l, 0, 24, text, styles, 8) && dl_text(l, w - 27, 40, text, styles, 8) &&
           dl_text(l, 40, -7, text, styles, 8) && dl_text(l, 41, h - 10, text, styles, 8) &&
           dl_clip(l, 53, 61, 21, 9) && dl_text(l, 40, 57, text, styles, 8) && dl_clip(l, 0, 0, w, h) &&
           dl_shape(l, DL_FRAME, 2, 2, w - 4, h - 4, 9) && dl_line(l, 8, 90, w - 8, h - 20, 10) &&
           dl_copy(l, 0, 24, 60, 16, 90, 80);
}

static int32_t draw(void)
{
    DlList l = {words, WORDS, 0};
    return picture(&l) ? gui_draw(&window, l.words, l.count, false) : -100;
}

static int32_t corner(void)
{
    DlList l = {words, WORDS, 0};
    return dl_fill(&l, 0, 0, CORNER, CORNER, 9) ? gui_draw(&window, l.words, l.count, false) : -100;
}

static int32_t burst(void)
{
    for (int32_t i = 0; i < BURST; i++) {
        int32_t status = i & 1 ? gui_resize(&window, W, H) : gui_resize(&window, SMALL_W, SMALL_H);
        status = status ? status : draw();
        if (status) {
            return status;
        }
    }
    return 0;
}

static int32_t present(void)
{
    int32_t bounds[4], status = gui_use_pixels(&window);
    DlList l = {words, WORDS, 0};
    if (status || !gui_pixels(&window) || !picture(&l)) {
        return status ? status : -100;
    }
    DlTarget t = {gui_pixels(&window), window.width, window.height, 0, software_font(), aevum_smooth_font, 0, 0, 0};
    return dl_run(&t, l.words, l.count, bounds) ? -101 : gui_present(&window);
}

static int32_t ask(uint32_t op, const void *payload, uint32_t bytes)
{
    KMessage msg = {0};
    msg.type = op;
    msg.size = bytes;
    memcpy(msg.data, payload, bytes);
    int32_t result = MsgSend(window.service, &msg, &msg);
    return result ? result : (int32_t)msg.type;
}

static bool list_refused(uint32_t page, int32_t handle, uint32_t offset, uint32_t size)
{
    GuiDraw request = {window.handle, page, {handle, offset, size}, 0};
    return ask(GUI_DRAW, &request, sizeof request) == KERR_INVALID;
}

static bool images_refused(int32_t handle, int32_t w, int32_t h)
{
    GuiImages request = {window.handle, handle, w, h};
    return ask(GUI_IMAGES, &request, sizeof request) == KERR_INVALID;
}

/* 0, or which check failed. */
static int32_t refusals(void)
{
    DlList l = {words, WORDS, 0};
    KSharedRange page = {window.handle, GUI_HEADER_BYTES, W * H};
    if (gui_pixels(&window) || !gui_alive(&window) || gui_present(&window) != KERR_INVALID ||
        gui_present_rect(&window, 0, 0, 4, 4) != KERR_INVALID || ask(GUI_PRESENT, &page, sizeof page) != KERR_INVALID) {
        return 1;
    }
    dl_pixels(&l, 0, 0, 8, 8, -1);
    if (gui_draw(&window, l.words, l.count, false) != KERR_INVALID) {
        return 2;
    }
    l.count = 0;
    dl_pixels(&l, 0, 0, 8, 8, 0);
    if (gui_draw(&window, l.words, l.count, false) != KERR_INVALID) {
        return 3;
    }
    int32_t other = ShmCreate(GUI_DRAWABLE_BYTES), own = window.handle;
    if (other < 0 || !ShmMap(other, 0, GUI_DRAWABLE_BYTES) || !list_refused(0, other, GUI_DRAWABLE_LIST, 0)) {
        return 4;
    }
    ShmClose(other);
    if (!list_refused(GUI_HEADER_BYTES, own, GUI_DRAWABLE_LIST, 0) || !list_refused(0, own, 0, 0) ||
        !list_refused(0, own, GUI_DRAWABLE_LIST - 4, 4) || !list_refused(0, own, GUI_DRAWABLE_LIST + 4, GUI_DRAW_BYTES) ||
        !list_refused(0, own, GUI_DRAWABLE_BYTES + 4, 0)) {
        return 5;
    }
    if (!images_refused(own, W, H) || !images_refused(other, W, H) || !images_refused(0, W + 1, H) ||
        !images_refused(0, W, 0) || gui_resize(&window, 1028, H) != KERR_INVALID) {
        return 6;
    }
    return 0;
}

static int32_t obey(int32_t order)
{
    switch (order) {
    case 'd':
    case 'l':
        return draw();
    case 'c':
        return corner();
    case 'r':
        return burst();
    case 's':
        return gui_resize(&window, SMALL_W, SMALL_H);
    case 'b':
        return gui_resize(&window, W, H);
    case 'p':
        return present();
    default:
        return -1;
    }
}

int main(int argc, char **argv)
{
    uint32_t event;
    if (gui_open_drawable(&window, "Drawable", W, H, 64, 64)) {
        return 1;
    }
    if (argc > 1) {
        Print("DRAW LEFT %d\n", draw());
        if (argv[1][0] == 't') {
            *(volatile uint32_t *)0 = 0;
        }
        return 0;
    }
    Print("DRAW CHECKS %d\n", refusals());
    for (;;) {
        while (gui_poll(&window, &event) == 1) {
            if (event == GUI_EVENT_EXPOSE) {
                exposed++;
                draw();
            }
        }
        if (KeyAvail()) {
            int32_t c = GetChar();
            if (c == 'q') {
                return gui_close(&window);
            }
            int32_t result = obey(c);
            Print("DRAW %c %d %d\n", c, result, exposed);
        }
        TaskSleep(10);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
