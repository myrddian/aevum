/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "studio.h"

static bool ctrl, shift, dragging;

static void back(void)
{
    if (vm.depth) {
        stop_run();
    } else if (panel != DRAW) {
        change_panel(DRAW);
    } else if (learning) {
        coach_action(0);
    } else if (trial) {
        book_action(4);
    } else {
        if (project->draft[0]) {
            edited();
        }
        project->draft[0] = 0;
        project->cursor = 0;
        project->recall = 0;
        focus = 0;
        message("");
    }
}

static void file_action(int n)
{
    if (n == 0) {
        file_menu(SAVE_AS);
    } else if (n == 1) {
        file_menu(OPEN);
    } else if (n == 2) {
        file_menu(PICTURE);
    } else if (n == 3) {
        confirm(CLEAR_ALL);
    } else if (n == 4) {
        confirm(LEAVE);
    } else {
        back();
    }
}

static void accept(void)
{
    if (panel == GALLERY) {
        gallery_open();
    } else if (panel == FILES) {
        file_action(choice);
    } else if (panel == CONFIRM) {
        confirm(pending);
    } else if (panel == BOOK) {
        book_action(2);
    } else if (panel == HISTORY_VIEW) {
        if (project->entries) {
            keep_history(false);
        }
    } else if (panel == DRAW) {
        if (learning && solved && !project->draft[0]) {
            coach_action(4);
        } else {
            run(false);
        }
    } else {
        choose_file();
    }
}

void press(int x, int y)
{
    if (x < 0 || y < 0 || x >= WIDTH || y >= HEIGHT) {
        return;
    }
    focus = 0;
    if (vm.paused && y < 416) {
        debug_click(x, y);
    } else if (y < 32) {
        menu_click(x);
    } else if (y >= 416) {
        if (x < 300) {
            toolbar(5 + x / 75);
        } else {
            speed = (x - 300) / 60;
            edited();
        }
    } else if (vm.depth) {
        return;
    } else if (panel == GALLERY) {
        gallery_click(x, y);
    } else if (panel == EDIT) {
        edit_click(x, y, false);
        dragging = true;
    } else if (panel == BOOK && y >= 312 && y < 352) {
        book_action(x < 80 ? 0 : x < 160 ? 1 : x < 244 ? 2 : x < 324 ? 5 : x < 400 ? 3 : 4);
    } else if (panel == FILES && y >= 88 && y < 328) {
        file_action((y - 88) / 40);
    } else if (panel == CONFIRM && y >= 200 && y <= 248) {
        if (x < 160) {
            back();
        } else if (x < 320) {
            file_menu(SAVE_AS);
        } else {
            confirm(pending);
        }
    } else if (panel == OPEN && y >= 128 && y < 328) {
        int n = (y - 128) / 20;
        if (n < file_count) {
            strcpy(filename, files[n]);
            choose_file();
        }
    } else if (panel == HISTORY_VIEW && y >= 316 && x >= 336) {
        keep_history(true);
    } else if (panel == HISTORY_VIEW && y >= 72 && y < 312) {
        int n = (y - 72) / 20 + history_top();
        if (n < project->entries) {
            choice = n;
            accept();
        }
    } else if (panel >= SAVE_AS && panel <= PICTURE && y >= 70 && y < 120) {
        choose_file();
    } else if (panel == DRAW && inspect && y < 352) {
        message("Position shown in the inspector.");
    }
}

static void menu_arrow(int scan)
{
    int move = scan == 82 || scan == 80 ? -1 : 1;
    if (panel == GALLERY) {
        gallery_move((scan == 82 || scan == 81) ? 3 * move : move);
    } else if (panel == BOOK) {
        book_action(move > 0);
    } else if (panel == DRAW) {
        if (scan == 82 || scan == 81) {
            history(-move);
        } else if (scan == 80 && project->cursor) {
            project->cursor--;
        } else if (scan == 79 && project->draft[project->cursor]) {
            project->cursor++;
        }
    } else {
        int n = panel == FILES ? 6 : panel == OPEN ? file_count : project->entries;
        if (n) {
            choice = (choice + n + move) % n;
        }
        if (panel == OPEN && n) {
            strcpy(filename, files[choice]);
        }
    }
}

static void shortcut(int scan)
{
    if (scan == 21) {
        reset_drawing();
        return;
    }
    if (vm.depth) {
        return;
    }
    if (scan == 10 && !trial) {
        gallery();
    } else if (scan == 23 && !trial) {
        learn();
    } else if (scan == 22 && !trial && shift) {
        copy_page();
    } else if (scan == 22 && !trial) {
        file_menu(SAVE_AS);
    } else if (scan == 18 && !trial) {
        file_menu(OPEN);
    } else if (scan == 20) {
        if (learning) {
            coach_action(0);
        } else if (trial) {
            book_action(4);
        } else {
            confirm(LEAVE);
        }
    } else if (scan == 29 && panel == DRAW) {
        undo_reset();
    } else if (panel == EDIT) {
        edit_key(scan, shift, true);
    }
}

static void key(int scan)
{
    if (scan == 41) {
        back();
        return;
    }
    if (ctrl) {
        shortcut(scan);
        return;
    }
    if (debug_key(scan)) {
        return;
    }
    if (learning && scan == 59 && !vm.depth) {
        coach_action(3);
    } else if (scan == 58) {
        toolbar(1);
    } else if (scan == 59) {
        toolbar(2);
    } else if (scan == 60) {
        toolbar(4);
    } else if (scan == 61) {
        toolbar(3);
    } else if (scan == 62) {
        toolbar(5);
    } else if (scan == 63) {
        toolbar(6);
    } else if (scan == 64) {
        toolbar(7);
    } else if (scan == 65) {
        speed = (speed + 1) % 3;
        edited();
    } else if (scan == 66 && !trial) {
        toolbar(9);
    } else if (vm.depth) {
        return;
    } else if (scan == 43 && panel != EDIT) {
        int total = trial ? 10 : 12;
        focus = (focus + (shift ? total - 1 : 1)) % total;
    } else if (panel == EDIT) {
        edit_key(scan, shift, false);
    } else if (scan >= 79 && scan <= 82) {
        menu_arrow(scan);
    } else if (panel == DRAW) {
        if (scan == 74) {
            project->cursor = 0;
        }
        if (scan == 77) {
            project->cursor = strlen(project->draft);
        }
        if (scan == 75 && project->scroll < ROWS - 2) {
            project->scroll++;
        }
        if (scan == 78 && project->scroll) {
            project->scroll--;
        }
    }
}

static void prompt_char(int c)
{
    edited();
    int n = strlen(project->draft), at = project->cursor;
    char *s = project->draft;
    if (c == 8 || c == 127) {
        if (at) {
            memmove(s + at - 1, s + at, n - at + 1);
            project->cursor--;
        }
    } else if (c >= 32 && c < 127 && n < LINE - 1) {
        memmove(s + at + 1, s + at, n - at + 1);
        s[at] = c;
        project->cursor++;
    }
}

static void character(int c)
{
    if (ctrl || c == 27) {
        return;
    }
    if (vm.depth) {
        type_answer(c);
        return;
    }
    notice[0] = 0;
    if ((c == '\r' || c == '\n') && focus) {
        toolbar(focus - 1);
        focus = 0;
    } else if (panel == EDIT) {
        edit_char(c);
    } else if (c == '\r' || c == '\n') {
        accept();
    } else if (panel == DRAW) {
        prompt_char(c);
    } else if (panel == CONFIRM) {
        if (upper(c) == 'S') {
            file_menu(SAVE_AS);
        } else if (upper(c) == 'N') {
            back();
        }
    } else if (panel == HISTORY_VIEW && upper(c) == 'A') {
        keep_history(true);
    } else if (panel == BOOK) {
        if (upper(c) == 'E') {
            book_action(5);
        }
        if (upper(c) == 'K') {
            book_action(3);
        }
        if (upper(c) == 'B') {
            book_action(4);
        }
    } else if (panel >= SAVE_AS && panel <= PICTURE) {
        int n = strlen(filename);
        if ((c == 8 || c == 127) && n) {
            filename[n - 1] = 0;
        } else if (c >= 32 && c < 127 && n < 40) {
            filename[n] = c;
            filename[n + 1] = 0;
        }
    }
}

void input(uint32_t event)
{
    int kind = event >> 24, scan = event & 65535;
    bool down = (event & 65536) != 0;
    dirty = true;
    if (kind == 1) {
        if (scan == 224 || scan == 228) {
            ctrl = down;
        } else if (scan == 225 || scan == 229) {
            shift = down;
        } else if (down) {
            key(scan);
        }
    } else if (kind == 7) {
        character(event & 0x1fffff);
    } else if (kind == 2) {
        mx = (event & 1023) - (standalone ? 80 : 0);
        my = ((event >> 10) & 1023) - (standalone ? 16 : 0);
        if (panel == DRAW && mx >= 0 && mx < WIDTH && my >= 32 && my < 352) {
            mouse_x = mx - 240;
            mouse_y = 192 - my;
        }
        if (panel == EDIT && dragging) {
            edit_click(mx, my, true);
        }
    } else if (kind == 3 && (scan & 255) == 1) {
        button = down && panel == DRAW && mx >= 0 && mx < WIDTH && my >= 32 && my < 352;
        if (down) {
            press(mx, my);
        } else {
            dragging = false;
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
