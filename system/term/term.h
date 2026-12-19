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
 * term.c the program and its menus, view.c the TermView class, history.c its reads of the console
 * and its scrollback, select.c the selection, copy and paste, ink.c colours, keys.c input and
 * wait.c the wait between turns. */

#include <stdbool.h>
#include <stdint.h>

#include <kernel.h>

#include "kit.h"

#define TERM_MARGIN 4    /* pixels of body colour on every side of the text */
#define TERM_BAR 16       /* the scroll bar's width, at the right edge inside the margin */
#define TERM_COLS_MAX 128 /* a console's largest size (spec/abi/kernel-v5.md ConCreate) */
#define TERM_ROWS_MAX 64
#define TERM_ATTRS 256
#define TERM_TURN_MS 10    /* a turn's sleep while anything happens */
#define TERM_WATCHER "TERMWAKE" /* the watcher thread's task name (wait.c) */
#define TERM_PASTE_MAX 4096 /* the most bytes of a paste: a longer clipboard text pastes this much */

/* The menus' commands (term.c term_menu_send). */
enum { TERM_CMD_CLOSE = 1, TERM_CMD_COPY, TERM_CMD_PASTE, TERM_CMD_SMOOTH, TERM_CMD_CLASSIC };

/* A text attribute's palette indices: fg is bits 3:0 through the console colour map, bg bits 7:4.
 * Built from the window's theme (ink.c). */
typedef struct {
    uint8_t fg[TERM_ATTRS];
    uint8_t bg[TERM_ATTRS];
} TermInk;

void term_ink_build(const struct KitTheme *theme, TermInk *ink);

/* The modifier keys held down, tracked from their presses and releases (HID 224 and 228 Ctrl, 225
 * and 229 Shift), as CREATE tracks Ctrl: a bit per key. eaten is the key of a shortcut TERM took,
 * until its release: its character and release are not pushed either. */
typedef struct {
    uint32_t held;
    uint32_t eaten;
} TermKeys;

/* What term_keys_event did with an event. */
enum { TERM_KEY_OTHER, TERM_KEY_PUSHED, TERM_KEY_EATEN, TERM_KEY_COPY, TERM_KEY_PASTE };

/* Pushes a key or character event to console and tracks the modifiers, but for Ctrl+Shift+C and
 * Ctrl+Shift+V, which it returns as TERM_KEY_COPY and TERM_KEY_PASTE and keeps from the console
 * with their characters and releases (TERM_KEY_EATEN). A focus lost forgets the keys held. Returns
 * TERM_KEY_OTHER for any other event, which it leaves alone. */
int32_t term_keys_event(TermKeys *keys, int32_t console, const KitEvent *event);
bool term_keys_ctrl(const TermKeys *keys);
bool term_keys_shift(const TermKeys *keys);

/* A cell of the content: line is the history's serial at which the line scrolls out (a history row
 * is below the serial, live row r at serial + r), so a selection stays with its text as output
 * scrolls; col is its column. */
typedef struct {
    uint32_t line;
    int32_t col;
} TermCell;

/* The selection, whole cells from from to to in reading order either way round; shown while on.
 * dragging: the pointer was pressed in the text and has not been released. */
typedef struct {
    bool on;
    bool dragging;
    TermCell from, to;
} TermSelection;

/* A paste still to push: bytes at to size, pushed as the console's queue takes them. */
typedef struct {
    uint32_t at, size;
    uint8_t bytes[TERM_PASTE_MAX];
} TermPaste;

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
    int32_t bar_range, bar_value; /* what the bar was last given */
    int32_t cursor_x, cursor_y;
    bool smooth;     /* the smooth font, or Classic */
    bool inked;      /* ink was built for ink_stamp */
    uint32_t ink_stamp;
    TermInk ink;
    TermKeys keys;
    TermSelection select;
    TermPaste paste;
    bool closing;    /* File's Close was chosen */
    bool input;      /* an event other than the timer came since the main loop last looked */
    bool pushed;     /* a key or character went to the console since the main loop last looked */
    bool done;       /* the program has ended: the status line shows its exit code */
    KitObject *status;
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
/* Shows the program's exit code in the status line, over the bottom of the view (view.c). */
void term_view_done(TermView *view, int32_t code);

/* The wait between turns (wait.c). term_wait_start starts the watcher thread for the window, its
 * console and the program, child; term_wait_stop ends it. term_wait returns after the window's next
 * input, which it hands to the window, a console change, the program's end or 250 ms, or after a
 * turn's sleep, sleep, kept with quiet for the back-off, while a paste is typed or with no watcher. */
void term_wait_start(KitWindow *kw, int32_t console, int32_t child);
void term_wait_stop(void);
void term_wait(KitWindow *kw, TermView *view, int32_t *sleep, int32_t *quiet);

/* Sends the window's menus, View's Smooth or Classic checked (term.c). */
void term_menu_send(KitWindow *kw, bool smooth);

/* The selection (select.c). A press of button 1 in the text starts one, motion extends it and the
 * release ends the drag; a press and release on one cell selects nothing. Each returns whether it
 * took the event. */
bool term_select_pointer(TermView *view, const KitEvent *event);
/* The selected columns of text row r of the view, from to before to: none when they are equal. */
void term_select_span(const TermView *view, int32_t r, int32_t *from, int32_t *to);
/* Clears the selection, marking its rows. */
void term_select_clear(TermView *view);
/* Puts the selected text on the clipboard: each line's cells with trailing blanks left out, the
 * lines joined by \n. */
void term_select_copy(TermView *view);
/* Reads the clipboard's text, its first TERM_PASTE_MAX bytes at most, to push to the console as characters. */
void term_paste(TermView *view);
/* Types text, its first TERM_PASTE_MAX bytes, to the program as a paste is typed (--type). */
void term_type(TermView *view, const char *text);
/* Pushes what is left of a paste, as far as the console's queue takes it; once a turn. */
void term_paste_feed(TermView *view);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
