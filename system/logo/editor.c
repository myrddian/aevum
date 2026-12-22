/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "studio.h"

static char clip[SOURCE + 1];
char listing[SOURCE + 1];

int line_start(int row)
{
    const char *s = project->editor.code;
    int n = 0;
    while (row > 0 && s[n]) {
        if (s[n++] == '\n') {
            row--;
        }
    }
    return n;
}

int line_number(int pos)
{
    int n = 0;
    for (int i = 0; i < pos && project->editor.code[i]; i++) {
        if (project->editor.code[i] == '\n') {
            n++;
        }
    }
    return n;
}

static int point_at(int row, int col)
{
    int i = line_start(row);
    const char *s = project->editor.code;
    while (col > 0 && s[i] && s[i] != '\n') {
        i++;
        col--;
    }
    return i;
}

static void position_cursor(int pos, bool extend)
{
    Editor *e = &project->editor;
    if (pos < 0 || pos > (int)strlen(e->code)) {
        return;
    }
    e->point = pos;
    if (!extend) {
        e->anchor = pos;
    }
    int row = line_number(pos);
    if (e->top > row) {
        e->top = row;
    }
    if (e->top + VISIBLE <= row) {
        e->top = row - VISIBLE + 1;
    }
    dirty = true;
}

int left_column(void)
{
    Editor *e = &project->editor;
    int col = e->point - line_start(line_number(e->point));
    return col < COLUMNS ? 0 : col - COLUMNS + 1;
}

void edit_click(int x, int y, bool extend)
{
    if (x < 32 || y < 64 || y >= 320) {
        return;
    }
    int row = (y - 64) / 16 + project->editor.top;
    position_cursor(point_at(row, left_column() + (x - 32) / 8), extend);
}

void replace_text(const char *s)
{
    Editor *e = &project->editor;
    int start = e->point < e->anchor ? e->point : e->anchor;
    int end = e->point + e->anchor - start;
    int n = strlen(s);
    if (strlen(e->code) - (end - start) + n > SOURCE) {
        message("This program is full.");
        return;
    }
    world->program = 0;
    strcpy(e->undo, e->code);
    e->undoable = true;
    e->redoable = false;
    memmove(e->code + start + n, e->code + end, strlen(e->code + end) + 1);
    memcpy(e->code + start, s, n);
    position_cursor(start + n, false);
    e->modified = true;
    edited();
}

bool keep(const char *s)
{
    Editor *e = &project->editor;
    int end = strlen(e->code);
    if (end + strlen(s) + 2 > SOURCE) {
        message(NO_SPACE);
        return false;
    }
    listing[0] = 0;
    if (end && e->code[end - 1] != '\n') {
        strcpy(listing, "\n");
    }
    strcat(listing, s);
    strcat(listing, "\n");
    position_cursor(end, false);
    replace_text(listing);
    change_panel(EDIT);
    return true;
}

void edit_error(int row)
{
    int start = line_start(row);
    position_cursor(start, false);
    position_cursor(point_at(row, SOURCE), true);
}

void keep_history(bool all)
{
    static char lines[HISTORY * (LINE + 1)];
    int used = 0;
    for (int i = 0; i < project->entries; i++) {
        if ((all && !project->kept[i]) || (!all && choice == i)) {
            strcpy(lines + used, project->history[i]);
            used += strlen(lines + used);
            lines[used++] = '\n';
        }
    }
    if (!used) {
        message("All saved in the editor.");
        return;
    }
    lines[used] = 0;
    keep(lines);
    if (panel != EDIT) {
        return;
    }
    project->unkept = false;
    for (int i = 0; i < project->entries; i++) {
        if (all || i == choice) {
            project->kept[i] = true;
        }
        if (!project->kept[i]) {
            project->unkept = true;
        }
    }
}

void edit_char(int c)
{
    Editor *e = &project->editor;
    int pos = e->point;
    if (c == 8 || c == 127) {
        if (e->anchor == pos) {
            if (!pos) {
                return;
            }
            e->anchor--;
        }
        replace_text("");
    } else if (c == '\n' || c == '\r') {
        int beg = line_start(line_number(pos));
        char indent[66] = "\n";
        int len = 1;
        while (beg < pos && e->code[beg++] == ' ' && len < 63) {
            indent[len++] = ' ';
        }
        if (pos && e->code[pos - 1] == '[') {
            indent[len++] = ' ';
            indent[len++] = ' ';
        }
        indent[len] = 0;
        replace_text(indent);
    } else if (c >= 32 && c < 127) {
        char s[2] = {0};
        s[0] = c;
        replace_text(s);
    }
}

static void clipboard(int scan)
{
    Editor *e = &project->editor;
    int start = e->point < e->anchor ? e->point : e->anchor;
    int n = e->point + e->anchor - 2 * start;
    if (scan == 25) {
        if (!standalone) {
            n = gui_clip_read(GUI_CLIP_TEXT, listing, SOURCE);
            if (n < 0) {
                message("No text that fits here.");
                return;
            }
            for (int i = 0; i < n; i++) {
                int c = listing[i];
                if (c != '\n' && (c < 32 || c > 126)) {
                    message("Paste plain Logo text.");
                    return;
                }
            }
            listing[n] = 0;
            strcpy(clip, listing);
        }
        if (*clip) {
            replace_text(clip);
        }
    } else if (n) {
        memcpy(clip, e->code + start, n);
        clip[n] = 0;
        if (!standalone) {
            GuiClipPart part = {GUI_CLIP_TEXT, 0, clip};
            part.size = n;
            if (gui_clip_copy(&part, 1)) {
                message("Clipboard busy.");
                return;
            }
        }
        if (scan == 27) {
            replace_text("");
        }
    }
}

static void shortcut(Editor *e, int scan)
{
    if (scan == 4) {
        e->anchor = 0;
        position_cursor(strlen(e->code), true);
    } else if (scan == 29 && e->undoable) {
        world->program = 0;
        strcpy(e->redo, e->code);
        strcpy(e->code, e->undo);
        e->undoable = false;
        e->redoable = true;
        e->modified = true;
        edited();
        position_cursor(strlen(e->code), false);
    } else if (scan == 28 && e->redoable) {
        replace_text(e->redo);
    } else if (scan == 6 || scan == 25 || scan == 27) {
        clipboard(scan);
    }
}

void edit_key(int scan, bool shift, bool ctrl)
{
    Editor *e = &project->editor;
    if (ctrl) {
        shortcut(e, scan);
        return;
    }
    int pos = e->point, row = line_number(pos), col = pos - line_start(row);
    if (scan == 74) {
        pos = line_start(row);
    } else if (scan == 77) {
        pos = point_at(row, SOURCE);
    } else if (scan == 79) {
        pos++;
    } else if (scan == 80) {
        pos--;
    } else if (scan == 82 || scan == 81) {
        pos = point_at(row + (scan == 82 ? -1 : 1), col);
    } else if (scan == 75 || scan == 78) {
        pos = point_at(row + (scan == 75 ? -VISIBLE : VISIBLE), col);
    } else if (scan == 76) {
        if (e->anchor == pos && e->code[pos]) {
            e->anchor++;
        }
        replace_text("");
        return;
    } else if (scan == 43 && !shift) {
        replace_text("  ");
        return;
    } else {
        return; /* a key that only types keeps the selection for its character */
    }
    position_cursor(pos, shift);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
