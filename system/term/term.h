/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_TERM_H
#define CONS32_TERM_H

/* TERM, the LIBKIT terminal (docs/superpowers/specs/2026-12-19-terminal-app-design.md): it owns a
 * virtual console (ADR 0027), runs a program on it, draws the console's cells as draw lists and
 * pushes the keys its window gets to the console. Its parts share this header:
 * term.c the program, view.c the TermView class, history.c its reads of the console and its
 * scrollback, ink.c colours and keys.c input. */

#include <stdbool.h>
#include <stdint.h>

#include <kernel.h>

#include "kit.h"

#define TERM_MARGIN 4    /* pixels of body colour on every side of the text */
#define TERM_BAR 16       /* the scroll bar's width, at the right edge inside the margin */
#define TERM_COLS_MAX 128 /* a console's largest size (spec/abi/kernel-v5.md ConCreate) */
#define TERM_ROWS_MAX 64
#define TERM_ATTRS 256

/* A text attribute's palette indices: fg is bits 3:0 through the console colour map, bg bits 7:4.
 * Built from the window's theme (ink.c). */
typedef struct {
    uint8_t fg[TERM_ATTRS];
    uint8_t bg[TERM_ATTRS];
} TermInk;

void term_ink_build(const struct KitTheme *theme, TermInk *ink);

/* The modifier keys held down, tracked from their presses and releases (HID 224 and 228 Ctrl, 225
 * and 229 Shift), as CREATE tracks Ctrl: a bit per key. */
typedef struct {
    uint32_t held;
} TermKeys;

/* Pushes a key or character event to console and tracks the modifiers. Returns false for any other
 * event, which it leaves alone. */
bool term_keys_event(TermKeys *keys, int32_t console, const KitEvent *event);
bool term_keys_ctrl(const TermKeys *keys);
bool term_keys_shift(const TermKeys *keys);

/* TermView, the one object of TERM's window: the console's cells inside a margin, and a scroll bar
 * over the console's history and its live rows. cells keeps the grid in the ring's order, as ConRows
 * copies it (spec/abi/kernel-v6.md#reading-changed-rows). back is how many history rows the view
 * shows above the live rows, 0 for live output; past holds those rows, the first shown on top, as
 * history held them at serial (spec/abi/kernel-v12.md). */
typedef struct {
    KitObject base;
    KitWindow *window;
    KitObject *bar;
    int32_t console; /* 0 until term_view_attach */
    int32_t cols, rows;
    int32_t top;     /* the grid row that holds console row 0 */
    uint32_t since;  /* ConRows' counter of the last read */
    bool all;        /* the next read copies every row and redraws them all */
    const ConHistory *history; /* null: no history */
    uint32_t serial; /* history's serial when cells and past were read */
    int32_t count;   /* history rows kept at serial */
    int32_t back;
    bool past_read;  /* past holds the rows that back and serial name; history rows are drawn only then */
    bool past_torn;  /* a poll ended with past unread: its rows are marked once it is read */
    int32_t bar_range, bar_value; /* what the bar was last given */
    int32_t cursor_x, cursor_y;
    bool smooth;     /* the smooth font, or Classic */
    bool inked;      /* ink was built for ink_stamp */
    uint32_t ink_stamp;
    TermInk ink;
    TermKeys keys;
    uint8_t cells[TERM_COLS_MAX * TERM_ROWS_MAX * 2];
    uint8_t past[TERM_ROWS_MAX][TERM_COLS_MAX * 2];
} TermView;

#define TERM_VIEW_CLASS "TermView"
extern const KitClassTable term_view_class;

/* The console size, clamped to 1..128 by 1..64, that a view's area holds inside the margin and
 * beside the scroll bar. */
void term_view_size(KitRect area, int32_t *cols, int32_t *rows);
/* Shows console, of cols by rows cells, with its history (null for none, from ConScrollback), in
 * the view of window kw, and reads it all at the next poll. */
void term_view_attach(TermView *view, KitWindow *kw, int32_t console, int32_t cols, int32_t rows,
                      const ConHistory *history);
/* Reads the rows, history and cursor that changed since the last poll and marks them for the next
 * step, moving the pixels of rows that only moved (history.c). */
void term_view_poll(TermView *view);
/* Shows back rows of history above the live rows, clamped to those kept; 0 is live output. Moves
 * the pixels already drawn and reads what comes into view (history.c). */
void term_view_back(TermView *view, int32_t back);
/* Marks the view's text rows first to first + count - 1, those that exist, for the next step. */
void term_view_mark(TermView *view, int32_t first, int32_t count);
/* The text area: the console's cells, inside the margin at the view's top left. */
KitRect term_view_text(const TermView *view);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
