/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "studio.h"

static bool ctrl, shift, dragging;
/* A button was outlined when Enter went down. The run it would stop may end before the character
 * arrives, which must not reach the prompt then. */
static bool enter_taken;

static bool typing_name(void)
{
    return panel >= SAVE_AS && panel <= PICTURE;
}

static void back(void)
{
    if (vm.depth) { /* a run ends first, whichever button is outlined */
        stop_run();
    } else if (focus && panel != EDIT && !only_buttons()) {
        focus_clear();
    } else if (panel == EDIT && !focus) {
        focus_move(1);
    } else if (panel == CONFIRM) {
        perform_action(ACT_CANCEL);
    } else if (panel != DRAW) {
        perform_action(ACT_BACK);
    } else if (trial && !project->draft[0]) {
        perform_action(ACT_LEAVE);
    } else {
        if (project->draft[0]) {
            edited();
        }
        project->draft[0] = 0;
        project->cursor = 0;
        project->recall = 0;
        message("");
    }
}

/* Enter in the main area. A question has none, so Enter without a button answers nothing. */
static void accept(void)
{
    if (panel == GALLERY) {
        gallery_open();
    } else if (panel == BOOK) {
        perform_action(ACT_TRY);
    } else if (panel == MANUAL) {
        manual_accept();
    } else if (panel == HISTORY_VIEW) {
        if (project->entries) {
            keep_history(false);
        }
    } else if (panel == DRAW) {
        if (learning && solved && !project->draft[0]) {
            perform_action(ACT_CHALLENGE);
        } else {
            run(false);
        }
    } else if (typing_name()) {
        perform_action(ACT_NAMED);
    }
}

void press(int x, int y)
{
    if (x < 0 || y < 0 || x >= WIDTH || y >= HEIGHT) {
        return;
    }
    focus_clear();
    if (click_control(x, y)) {
        return;
    }
    if (vm.paused) {
        debug_click(x, y);
    } else if (vm.depth) {
        return;
    } else if (panel == GALLERY) {
        gallery_click(x, y);
    } else if (panel == MANUAL) {
        manual_click(y);
    } else if (panel == EDIT) {
        edit_click(x, y, false);
        dragging = true;
    } else if (panel == OPEN && y >= 128 && y < 328) {
        int n = (y - 128) / 20;
        if (n < file_count) {
            strcpy(filename, files[n]);
            perform_action(ACT_NAMED);
        }
    } else if (panel == HISTORY_VIEW && y >= 72 && y < 312) {
        int n = (y - 72) / 20 + history_top();
        if (n < project->entries) {
            choice = n;
            accept();
        }
    } else if (panel == DRAW && inspect && y >= 32 && y < 352) {
        message("Position shown in the inspector.");
    }
}

static void menu_arrow(int scan)
{
    int move = scan == 82 || scan == 80 ? -1 : 1;
    if (panel == GALLERY) {
        gallery_move((scan == 82 || scan == 81) ? 3 * move : move);
    } else if (panel == BOOK) {
        perform_action(move > 0 ? ACT_NEXT : ACT_PREVIOUS);
    } else if (panel == MANUAL) {
        manual_move(move);
    } else if (panel == DRAW) {
        if (scan == 82 || scan == 81) {
            history(-move);
        } else if (scan == 80 && project->cursor) {
            project->cursor--;
        } else if (scan == 79 && project->draft[project->cursor]) {
            project->cursor++;
        }
    } else {
        int n = panel == OPEN ? file_count : project->entries;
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
        perform_action(learning ? ACT_RETRY : ACT_RESET);
        return;
    }
    if (vm.depth) {
        return;
    }
    if (scan == 10 && !trial) {
        perform_action(ACT_MY_WORK);
    } else if (scan == 23 && !trial) {
        perform_action(ACT_LEARN);
    } else if (scan == 22 && !trial) {
        perform_action(shift ? ACT_COPY : ACT_SAVE_PROGRAM);
    } else if (scan == 18 && !trial) {
        perform_action(ACT_OPEN_PROGRAM);
    } else if (scan == 20) {
        perform_action(trial ? ACT_LEAVE : ACT_QUIT);
    } else if (scan == 29 && panel == DRAW) {
        undo_reset();
    } else if (panel == EDIT) {
        edit_key(scan, shift, true);
    }
}

/* The button that F1 to F9 stand for, or 0. During a run only F5 to F8 work, and F3 in the
 * debugger. */
static int function_key(int scan)
{
    switch (scan) {
    case 62:
        return ACT_RUN;
    case 63:
        return ACT_STEP;
    case 64:
        return ACT_STOP;
    case 65:
        return ACT_SPEED;
    }
    if (vm.depth) {
        return vm.paused && scan == 60 ? ACT_WATCH : 0;
    }
    switch (scan) {
    case 58:
        return learning ? ACT_HINT : ACT_BOOK;
    case 59:
        return ACT_EDITOR;
    case 60:
        return learning ? 0 : ACT_INSPECT;
    case 61:
        return learning ? ACT_EDITOR : trial ? ACT_KEEP : ACT_HISTORY;
    case 66:
        return trial ? 0 : ACT_MY_WORK;
    }
    return 0;
}

/* The keys that move the outline. In the editor's main area Tab belongs to the program. */
static bool outline_key(int scan)
{
    if (scan == 43 && (focus || panel != EDIT)) {
        focus_move(shift ? -1 : 1);
        return true;
    }
    if (focus && scan >= 79 && scan <= 82) {
        focus_move(scan == 79 || scan == 81 ? 1 : -1);
        return true;
    }
    return false;
}

static void prompt_key(int scan)
{
    char *next = project->draft + project->cursor;
    if (scan == 74) {
        project->cursor = 0;
    } else if (scan == 77) {
        project->cursor = strlen(project->draft);
    } else if (scan == 75 && project->scroll < ROWS - 2) {
        project->scroll++;
    } else if (scan == 78 && project->scroll) {
        project->scroll--;
    } else if (scan == 76 && *next) {
        edited();
        memmove(next, next + 1, strlen(next));
    }
}

static void key(int scan)
{
    if (scan == 41) {
        back();
        return;
    }
    if (ctrl) {
        if (panel != CONFIRM || scan == 20) { /* Ctrl+Q also works in a question */
            shortcut(scan);
        }
        return;
    }
    if (outline_key(scan) || panel == CONFIRM) { /* a question shows all its other keys */
        return;
    }
    if (scan >= 74 && scan <= 78) { /* Home, Page Up, Delete, End and Page Down act on the text */
        focus_clear();
    }
    if (debug_key(scan)) {
        return;
    }
    int action = function_key(scan);
    if (action) {
        perform_action(action);
    } else if (vm.depth) {
        return;
    } else if (panel == EDIT) {
        edit_key(scan, shift, false);
    } else if (scan >= 79 && scan <= 82) {
        menu_arrow(scan);
    } else if (panel == DRAW) {
        prompt_key(scan);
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

/* A letter that stands for a button, on a screen where nothing is typed. */
static void letter_key(int c)
{
    if (panel == CONFIRM) {
        int action = c == 'S' ? ACT_SAVE_AS : c == 'K' ? ACT_KEEP : c == 'N' ? ACT_CANCEL : 0;
        if (offered(action)) {
            perform_action(action);
        }
    } else if (panel == HISTORY_VIEW && c == 'A') {
        perform_action(ACT_KEEP_ALL);
    } else if (panel == BOOK && c == 'E') {
        perform_action(ACT_EDIT_EXAMPLE);
    } else if (panel == BOOK && c == 'K') {
        perform_action(ACT_KEEP_EXAMPLE);
    } else if (panel == BOOK && c == 'B') {
        perform_action(ACT_BACK);
    }
}

static void name_char(int c)
{
    int n = strlen(filename);
    if ((c == 8 || c == 127) && n) {
        filename[n - 1] = 0;
    } else if (c >= 32 && c < 127 && n < 40) {
        filename[n] = c;
        filename[n + 1] = 0;
    }
}

static void character(int c)
{
    bool enter = c == '\r' || c == '\n';
    if (ctrl || c == 27 || c == '\t') { /* Tab acts on its key, as not every host types it */
        return;
    }
    if (!vm.depth) {
        notice[0] = 0;
    }
    if (enter && (focus_press() || enter_taken)) {
        enter_taken = false;
        return;
    }
    focus_clear();
    if (vm.depth) {
        type_answer(c);
    } else if (panel == EDIT) {
        edit_char(c);
    } else if (enter) {
        accept();
    } else if (panel == DRAW) {
        prompt_char(c);
    } else if (typing_name()) {
        name_char(c);
    } else {
        letter_key(upper(c));
    }
}

void input(uint32_t event)
{
    int kind = event >> 24, scan = event & 65535;
    bool down = (event & 65536) != 0;
    if (kind != 1 || down) { /* letting go of a key changes nothing that shows */
        dirty = true;
    }
    if (kind == 1) {
        if (scan == 40 || scan == 88) { /* Enter, also on the keypad. Its release forgets it. */
            enter_taken = down && focus;
        }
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
