/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef LOGO_CONTROLS_H
#define LOGO_CONTROLS_H

/* The buttons of each Logo screen. The host tests compile this, so no guest headers. */
#include <stdbool.h>

#define MAX_CONTROLS 24
#define PICTURES_PER_PAGE 6
#define TOP_BAR 0 /* y of each bar */
#define BOTTOM_BAR 416

enum { DRAW, EDIT, BOOK, FILES, SAVE_AS, OPEN, PICTURE, CONFIRM, HISTORY_VIEW, GALLERY, SHELF,
       MANUAL };

/* Zero is left free to mean no button. */
enum {
    ACT_RUN = 1, ACT_STEP, ACT_STOP, ACT_RESET, ACT_SPEED,
    ACT_FILE, ACT_BOOK, ACT_EDITOR, ACT_HISTORY, ACT_INSPECT, ACT_MY_WORK, ACT_LEARN,
    ACT_LEAVE, ACT_HINT, ACT_RETRY, ACT_CHALLENGE, ACT_KEEP, ACT_WATCH,
    ACT_SAVE_PROGRAM, ACT_OPEN_PROGRAM, ACT_SAVE_PICTURE, ACT_NEW, ACT_QUIT, ACT_BACK,
    ACT_CANCEL, ACT_SAVE_AS, ACT_CONFIRM, ACT_NAMED, ACT_KEEP_ALL,
    ACT_PREVIOUS, ACT_NEXT, ACT_TRY, ACT_EDIT_EXAMPLE, ACT_KEEP_EXAMPLE,
    ACT_NEW_PICTURE, ACT_COPY, ACT_EXAMPLES, ACT_MANUAL, ACT_WORDS
};

typedef struct {
    int panel, entries, files, pictures;
    bool learning, trial, solved, running, paused, session, draft, reference;
    bool reading, sample; /* manual: a page is open, and it has an example */
    bool first_page, last_page; /* manual: no page before this one, or none after it */
    bool manual;                /* the example on practice paper came from the manual */
    bool replacing;       /* question: replace a file, rather than discard work */
    bool keeping;         /* question: leave an example that was changed */
    bool answering;       /* the program waits for a typed answer */
    bool one_key;         /* and the first key is the answer */
    bool paper_only;      /* debugger: the watch panel is hidden */
    bool last;            /* learn: this is the last challenge */
} Screen;

typedef struct {
    int x, y, w, h, action, colour;
    const char *name, *key, *hint;
} Control;

int list_controls(const Screen *screen, Control *out); /* usable buttons, in Tab order */
const char *screen_hint(const Screen *screen);         /* hint with no button outlined, or "" */

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
