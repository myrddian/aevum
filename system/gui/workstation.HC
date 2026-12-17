/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The indexed atlas survives page flips. Rebuild the view and upload the
// art once per display epoch. Indices 0..15 remain available to clients.
#include "../../build/desk_art.h"

static CoreResource art_pixels;
static CoreView art;
static U8 art_data[GUI_WIDTH * 80];

static Bool Workstation(class Theme *t)
{
    return CompactDisplay() && !strcmp(t->name, "FRIENDLY");
}

static U0 ShadowPalette(class Theme *t);

static U0 ArtOpen(class Theme *t)
{
    CoreSurface s = {0, GUI_WIDTH, 80, GUI_WIDTH, 8, CORE_VRAM, 0, 0};
    CoreSurface info;
    if (!art_pixels && !failure) {
        failure = core_alloc(display, CORE_VRAM, sizeof(art_data), 0, &art_pixels);
    }
    if (!failure && (!art || core_view_info(display, art, &info))) {
        U8 *dst = art_data;
        for (I32 i = 0; i < sizeof(art_runs) / 4; i++) {
            U32 run = art_runs[i];
            __builtin_fillb(dst, run & 255, run >> 8);
            dst += run >> 8;
        }
        failure = core_upload(display, art_pixels, 0, art_data, sizeof(art_data), NULL);
        if (!failure) {
            failure = core_view(display, art_pixels, &s, &art);
        }
    }
    if (!failure) {
        failure = core_palette(display, 0, 64, art_colours, 32);
    }
    if (!failure) {
        ShadowPalette(t);
    }
    if (Workstation(t)) {
        t->bar = 6;
        t->bar_text = 0;
        t->icon = 7;
        t->icon_back = 1;
        t->title = 6;
        t->title_text = 0;
        t->upper = false;
        TextPaneInks(t);
    }
}

static U0 ArtObject(U8 *icon, I32 top)
{
    // Slot 6, the blank page, stands for every other name.
    U8 *names[8] = {"shell", "files", "paint", "music", "settings", "lisp", "", "logo"};
    I32 i = 0;
    while (i < 8 && strcmp(names[i], icon)) {
        i++;
    }
    if (i == 8) {
        i = 6;
    }
    CoreRect src = {i * 56, 32, 56, 48};
    if (ScreenDraft()) {
        failure = draw_key(&draft, back, 32, top, art, src, 0, 0);
    }
}

static U0 ArtButton(I32 x, I32 y, I32 width, Bool active)
{
    I32 sy = active ? 48 : 32;
    CoreRect left = {448, sy, width - 1, 16};
    CoreRect right = {703, sy, 1, 16};
    if (ScreenDraft()) {
        failure = draw_copy(&draft, back, x, y, art, left, 0);
    }
    if (ScreenDraft()) {
        failure = draw_copy(&draft, back, x + width - 1, y, art, right, 0);
    }
}

static U0 ArtEmblem()
{
    CoreRect src = {864, 32, 16, 16};
    if (ScreenDraft()) {
        failure = draw_key(&draft, back, 464, 0, art, src, 0, 0);
    }
}

// A taskbar button, 136 pixels of the 144 the art holds: its left part and its last column.
static U0 ArtTask(I32 x, Bool active, Bool hidden)
{
    I32 sy = hidden ? 64 : (active ? 48 : 32);
    CoreRect src = {712, sy, 135, 16};
    CoreRect right = {855, sy, 1, 16};
    if (ScreenDraft()) {
        failure = draw_copy(&draft, back, x, GUI_DOC_ROW * 16, art, src, 0);
    }
    if (ScreenDraft()) {
        failure = draw_copy(&draft, back, x + 135, GUI_DOC_ROW * 16, art, right, 0);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
