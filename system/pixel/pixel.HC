/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// PIXEL. A 16-colour sprite editor in a shared LIBGUI pane.
#include <cons32.h>
#include <cons32_gui.h>
#include <string.h>

#define WIDTH 488
#define HEIGHT 504
#define GRID_X 12
#define GRID_Y 40
#define INKS_X 288
#define INKS_Y 66
#define MAX_SIDE 32
#define MAX_AREA 1024
#define FRAMES 8
#define LAYERS 3
#define SIGNATURE 0x31525053u
#define HISTORY 16

class Rect {
    I32 x, y, w, h;
};

static GuiWindow window;

class Project {
    U32 signature;
    I32 side, count, shown;
    U8 ticks[FRAMES];
    U8 data[FRAMES * LAYERS * MAX_AREA];
};

#define SIDE doc.side
#define AREA (SIDE * SIDE)
#define STRIDE (AREA * LAYERS)
#define ZOOM (256 / SIDE)

static class Project doc;
static I32 frame, layer;
static U8 *pixels;
static U8 flat[FRAMES][MAX_AREA];
static U32 revision, saved_revision, sequence;
static Bool legacy, onion, playing, confirm_export;
static U32 since;
static I32 tool = 'P';
static U8 ink = 9;
static I32 mx = -1, my = -1;
static I32 cx, cy;
static I32 start_x, start_y;
static Bool dragging, confirm_quit;
static class Rect mark;
static const U8 *notice = "READY";
static const U8 *path = "/WORK/PIXEL.SPR";
static const U8 *digits = "0123456789ABCDEF";

#include "animation.HC"
#include "edit.HC"
#include "transfer.HC"
#include "project.HC"
#include "commands.HC"
static Bool OnGrid();
#include "render.HC"

static Bool OnGrid()
{
    return mx >= GRID_X && mx < GRID_X + 256 && my >= GRID_Y && my < GRID_Y + 256;
}

static Bool Motion(U32 event)
{
    mx = event & 1023;
    my = (event >> 10) & 1023;
    if (!OnGrid()) {
        return false;
    }
    I32 x = (mx - GRID_X) / ZOOM;
    I32 y = (my - GRID_Y) / ZOOM;
    if (cx == x && cy == y) {
        return false;
    }
    if (dragging) {
        if (tool == 'M') {
            Select(x, y);
        } else {
            Trace(x, y);
        }
    }
    cx = x;
    cy = y;
    return true;
}

static U0 Press(I32 button)
{
    confirm_quit = false;
    if (OnGrid() && button == 3) {
        Flatten(frame);
        ink = flat[frame][cy * SIDE + cx];
        Tool('P');
    } else if (button == 1 && OnGrid()) {
        playing = false;
        confirm_export = false;
        BeginStroke();
    } else if (button == 1 && mx >= INKS_X && mx < INKS_X + 160 &&
               my >= INKS_Y && my < INKS_Y + 44) {
        ink = (my - INKS_Y) / 22 * 8 + (mx - INKS_X) / 20;
        Tool('P');
    } else if (button == 1) {
        PanelClick();
    }
}

static Bool Input(U32 event, Bool *dirty)
{
    static U32 ctrl;
    U32 kind = event >> 24;
    I32 scan = event & 65535;
    Bool down = (event & 65536) != 0;

    if (kind == 2) {
        *dirty = Motion(event) || *dirty;
    } else if (kind == 3) {
        if (down) {
            Press(event & 255);
            *dirty = true;
        } else if ((event & 255) == 1) {
            dragging = false;
        }
    } else if (kind == 1 && (scan == 224 || scan == 228)) {
        U32 bit = scan == 224 ? 1 : 2;
        ctrl = down ? ctrl | bit : ctrl & ~bit;
    } else if (kind == 1 && down && ctrl && scan >= 4 && scan <= 29) {
        *dirty = true;
        return Command('A' + scan - 4);
    } else if (kind == 7 && !ctrl) {
        *dirty = true;
        return Command(event & 0x1fffff);
    }
    return true;
}

static I32 Run()
{
    Bool dirty = true;
    U32 event;

    for (;;) {
        I32 got = gui_poll(&window, &event);
        if (got < 0) {
            return got;
        }
        if (got) {
            if (!Input(event, &dirty)) {
                return 0;
            }
        } else if (dirty || Advance()) {
            U8 *page = gui_pixels(&window);
            if (!page) {
                return KERR_NOT_FOUND;
            }
            Draw(page);
            I32 result = gui_present(&window);
            if (result && result != KERR_BUSY) {
                return result;
            }
            dirty = result != 0;
        } else {
            TaskSleep(10);
        }
    }
}

I32 main(I32 argc, U8 **argv)
{
    if (argc > 3) {
        Print("usage: PIXEL [file.SPR [8|16|32]] or PIXEL file.PX\n");
        return 1;
    }
    if (argc >= 2) {
        path = argv[1];
    }
    if (!Load(argc == 1, argc == 3 ? argv[2] : NULL)) {
        Print("Cannot open %s. Check the format and sprite size.\n", path);
        return 1;
    }
    Refresh();
    I32 result = gui_open(&window, "Pixel   Sprite Studio", WIDTH, HEIGHT);
    if (result != 0) {
        Print("PIXEL needs a GUI session (%d)\n", result);
        return 1;
    }
    result = Run();
    while (gui_close(&window) == KERR_BUSY) {
        TaskSleep(10);
    }
    return result == 0 || result == KERR_NOT_FOUND ? 0 : 2;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
