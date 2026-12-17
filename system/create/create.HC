/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// CREATE keeps the source, world and build log in the studio's task, in a LIBKIT window on the
// desktop. The game runs as a separate program with its own graphics lease.
#include <cons32.h>
#include <cons32_gui.h>
#include <string.h>
#include "kit.h"
#define SCORE_DATA_ONLY 1
#include "world.h"

#define WIDTH 496
#define HEIGHT 600
#define CODE 0
#define MAP 1
#define ART 2
#define LOG 3
#define LIMIT 8192
#define ROWS 30
#define COLS 55
#define LOAD_Y 458

static KitWindow *studio;
static World world;
static U8 source[LIMIT + 1], original[LIMIT + 1];
static I32 length, caret, top, offset, tab = MAP, brush = 1, bank;
static Bool changed, selected;
static const U8 *notice = "READY   F5 TO PLAY";
static const U8 *code_path;
static Bool lisp, holy;
static const U8 *name = "GEMRUN";
static const U8 *hex = "0123456789ABCDEF";
static U8 file[53] = "/WORK/PIXEL.SPR";
static Bool replace_path = true;
static U8 log_rows[18][81];

#include "../gui/paint.HC"
static Bool Matches(const U8 *a, const U8 *b)
{
    while (*a && *b) {
        I32 c = *a++;
        if (c >= 'a' && c <= 'z') {
            c -= 32;
        }
        if (c != *b++) {
            return false;
        }
    }
    return !*a && !*b;
}

#include "assets.HC"
#include "project.HC"
#include "source.HC"
#include "render.HC"
#include "views.HC"
#include "studio.HC"

I32 main(I32 argc, U8 **argv)
{
    if (argc >= 2) {
        name = argv[1];
    }
    if (argc > 3 || !Project(argc == 3 ? argv[2] : NULL)) {
        Print("Cannot open project. Use CREATE [name [c|hc|lisp]].\n");
        return 1;
    }
    I32 result = StudioRun();
    if (result == STUDIO_NO_WINDOW) {
        Print("CREATE needs the desktop.\n");
        return 1;
    }
    return result == 0 || result == KERR_NOT_FOUND ? 0 : 2;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
