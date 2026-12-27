/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// CREATE keeps the source, world and build log in the studio's task, in a LIBKIT window on the
// desktop. The game runs as a separate program with its own graphics lease.
#include <aevum.h>
#include <aevum_gui.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#define SCORE_DATA_ONLY 1
#include "world.h"

#define LIMIT 8192

static KitWindow *studio;
static World world;
static U8 source[LIMIT + 1], original[LIMIT + 1];
static I32 length, caret, top, offset, brush = 1, bank;
static Bool changed, selected, build_failed;
static const U8 *notice = "READY   F5 TO PLAY";
static const U8 *code_path;
static Bool lisp, holy, pixels_only;
static const U8 *name = "GEMRUN";
static const U8 *hex = "0123456789ABCDEF";
static U8 log_rows[18][81];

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

#include "render.HC"
#include "sheets.HC"
#include "assets.HC"
#include "project.HC"
#include "source.HC"
#include "views.HC"
#include "codeview.HC"
#include "studio.HC"

// A leading -pixels draws the studio's window in pixels, never with draw lists, so that tests can
// compare the two (tests/gui/create_replay.py).
I32 main(I32 argc, U8 **argv)
{
    if (argc >= 2 && Matches(argv[1], "-PIXELS")) {
        pixels_only = true;
        argc--;
        argv++;
    }
    if (argc >= 2) {
        name = argv[1];
    }
    if (argc > 3 || !Project(argc == 3 ? argv[2] : NULL)) {
        Print("Cannot open project. Use CREATE [-pixels] [name [c|hc|lisp]].\n");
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
