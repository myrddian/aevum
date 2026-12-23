/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "logo-art.h"
#include "paint.h"
#include "words.h"

static void source_view(void)
{
    Editor *e = &project->editor;
    text(12, 40, e->modified ? "Program *" : "Program", 11, 1);
    if (trial) { /* Ctrl+S saves only the child's own program */
        text(340, 40, "F5 Run   F2 Paper", 7, 1);
    } else {
        text(228, 40, "F5 Run   Ctrl+S Save   F2 Paper", 7, 1);
    }
    int at = line_start(e->top), skip = left_column();
    int a = e->anchor < e->point ? e->anchor : e->point;
    int b = e->anchor + e->point - a;
    for (int r = 0; r < VISIBLE; r++) {
        int y = 64 + 16 * r;
        digits(0, y, (e->top + r + 1) * UNIT, 13, 1);
        int col = 0;
        while (e->code[at] && e->code[at] != '\n') {
            if (col >= skip && col < skip + COLUMNS) {
                char c[2] = {0};
                c[0] = e->code[at];
                int x = 32 + (col - skip) * 8;
                bool selected = at >= a && at < b;
                int ink = strchr("[]()", c[0]) ? 10 : 7;
                text(x, y, c, selected ? 1 : ink, selected ? 12 : 1);
                if (at == e->point) {
                    box(x, y, 2, 16, 11);
                }
            }
            col++;
            at++;
        }
        if (at == e->point && col >= skip && col < skip + COLUMNS) {
            box(32 + 8 * (col - skip), y, 2, 16, 11);
        }
        if (!e->code[at]) {
            break;
        }
        at++;
    }
    text(12, 328, "Ctrl+A All   C Copy   X Cut   V Paste   Z Undo   Y Redo", 6, 1);
}

static void reference(void)
{
    text(16, 44, "Word book    /    Number of inputs", 10, 1);
    int start = 1 + word_page * 20;
    for (int i = 0; i < 20 && i + start < L_EQ; i++) {
        int op = i + start, x = 16 + (i / 10) * 232, y = 76 + (i % 10) * 22;
        text(x, y, spelling(op), 11, 1);
        digits(x + 152, y, arity(op) * UNIT, 7, 1);
        if (variadic(op)) {
            text(x + 168, y, "+", 10, 1);
        }
    }
}

static void preview(void)
{
    box(356, 144, 96, 96, 7);
    for (int i = offsets[lesson]; i < offsets[lesson + 1]; i++) {
        int pixel = art[i] / 16;
        box(356 + pixel % 96, 144 + pixel / 96, 1, 1, art[i] % 16);
    }
    if (lesson == 6) {
        text(388, 184, "Ada", 1, 7);
    }
    turtle(404, 267, lesson * 30000, false);
}

static void book_view(void)
{
    if (word_book) {
        reference();
    } else {
        digits(16, 44, (lesson + 1) * UNIT, 10, 1);
        text(48, 44, lesson_title[lesson], 11, 1);
        text(16, 70, question[lesson], 7, 1);
        box(12, 96, 456, 206, 0);
        const char *s = example[lesson];
        for (int i = 0; i < 12 && *s; i++) {
            char line[55];
            copy_text(line, s, sizeof line);
            char *end = strchr(line, '\n');
            if (end) {
                *end = 0;
            }
            text(20, 102 + 16 * i, line, 7, 0);
            s += strlen(line);
            if (*s == '\n') {
                s++;
            }
        }
        preview();
    }
}

int history_top(void)
{
    return choice > 11 ? choice - 11 : 0;
}

static void history_view(void)
{
    text(16, 44, "Pick a line to keep in your program.", 11, 1);
    if (!project->entries) {
        text(16, 88, "Try a command first.", 7, 1);
    }
    int top = history_top();
    for (int i = top; i < project->entries && i < top + 12; i++) {
        if (project->kept[i]) {
            text(8, 72 + (i - top) * 20, "+", 11, 1);
        }
        text(20, 72 + (i - top) * 20, project->history[i], i == choice ? 10 : 7, 1);
    }
}

static void files_view(void)
{
    if (panel == FILES) {
        text(16, 44, "File    /    WORK / LOGO", 11, 1);
    } else if (panel == CONFIRM) {
        text(36, 112,
             pending == REPLACE         ? "Replace the existing file?"
             : pending == LEAVE_EXAMPLE ? "Keep your changed example?"
                                        : "Save failed. Leave unsaved work behind?",
             10, 1);
    } else {
        text(16, 44,
             panel == OPEN      ? "Open program"
             : panel == PICTURE ? "Save picture"
                                : "Save program",
             11, 1);
        box(16, 80, 340, 26, 0);
        text(20, 85, filename, 7, 0);
        box(20 + 8 * strlen(filename), 101, 8, 2, 11);
        if (panel == OPEN) {
            for (int i = 0; i < file_count; i++) {
                text(24, 128 + 20 * i, files[i], i == choice ? 10 : 7, 1);
            }
        } else {
            text(16, 142,
                 panel == PICTURE ? "Picture only. No turtle or controls."
                                  : "Saves the editor's code.",
                 7, 1);
            if (project->unkept) {
                text(16, 166, "Use History to keep prompt commands.", 10, 1);
            }
        }
    }
}

void pane(void)
{
    box(0, 32, WIDTH, PAPER, 1);
    box(8, 32, 464, 1, 13);
    box(8, 350, 464, 1, 13);
    if (panel == EDIT) {
        source_view();
    } else if (panel == BOOK) {
        book_view();
    } else if (panel == SHELF) {
        shelf_view();
    } else if (panel == MANUAL) {
        manual_view();
    } else if (panel == HISTORY_VIEW) {
        history_view();
    } else {
        files_view();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
