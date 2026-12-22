/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */
#include "studio.h"

void set_speed(int value)
{
    speed = value;
    edited();
}

/* Run or step. In the Book this opens the example first, and Step on blank paper with nothing to
 * run borrows the spiral example. */
static void start(bool step)
{
    if (step && !trial && !vm.depth && panel == DRAW && !project->draft[0] &&
        !project->editor.code[0]) {
        lesson = SPIRAL_LESSON;
        change_panel(BOOK);
    }
    if (vm.depth || panel != BOOK) {
        run(step);
    } else if (lesson < LESSONS) {
        book_action(ACT_EDIT_EXAMPLE);
        if (panel == EDIT) {
            run(step);
        }
    }
}

/* The two bars of the child's own paper and of an example. */
static bool bar_action(int action)
{
    switch (action) {
    case ACT_RUN:
    case ACT_STEP:
        start(action == ACT_STEP);
        return true;
    case ACT_STOP:
        stop_run();
        return true;
    case ACT_RESET:
        reset_drawing();
        return true;
    case ACT_SPEED:
        set_speed((speed + 1) % 3);
        return true;
    case ACT_FILE:
        file_menu(FILES);
        return true;
    case ACT_BOOK:
        change_panel(panel == BOOK ? DRAW : BOOK);
        return true;
    case ACT_EDITOR:
        change_panel(panel == EDIT ? DRAW : EDIT);
        return true;
    case ACT_HISTORY:
        choice = project->entries ? project->entries - 1 : 0;
        change_panel(HISTORY_VIEW);
        return true;
    case ACT_INSPECT:
        inspect = !inspect;
        return true;
    case ACT_MY_WORK:
        gallery();
        return true;
    case ACT_LEARN:
        learn();
        return true;
    default:
        return false;
    }
}

/* The Book, My work, and the bars of Learn and of the debugger. */
static bool page_action(int action)
{
    switch (action) {
    case ACT_HINT:
    case ACT_RETRY:
    case ACT_CHALLENGE:
        coach_action(action);
        return true;
    case ACT_LEAVE:
        if (learning) {
            coach_action(action);
        } else {
            book_action(action);
        }
        return true;
    case ACT_PREVIOUS:
    case ACT_NEXT:
        if (panel == GALLERY) {
            gallery_page(action == ACT_NEXT ? 1 : -1);
        } else {
            book_action(action);
        }
        return true;
    case ACT_TRY:
    case ACT_EDIT_EXAMPLE:
        book_action(action);
        return true;
    case ACT_KEEP: /* the example on the paper, or the one in the Book */
    case ACT_KEEP_EXAMPLE:
        book_action(ACT_KEEP_EXAMPLE);
        return true;
    case ACT_NEW_PICTURE:
        fresh_page();
        return true;
    case ACT_COPY:
        copy_page();
        return true;
    case ACT_WATCH:
        toggle_watch();
        return true;
    default:
        return false;
    }
}

/* The File menu, its questions and names, and History. */
static void file_action(int action)
{
    switch (action) {
    case ACT_SAVE_PROGRAM:
    case ACT_SAVE_AS:
        file_menu(SAVE_AS);
        break;
    case ACT_OPEN_PROGRAM:
        file_menu(OPEN);
        break;
    case ACT_SAVE_PICTURE:
        file_menu(PICTURE);
        break;
    case ACT_NEW:
        confirm(CLEAR_ALL);
        break;
    case ACT_QUIT:
        confirm(LEAVE);
        break;
    case ACT_CONFIRM:
        confirm(pending);
        break;
    case ACT_NAMED:
        choose_file();
        break;
    case ACT_KEEP_ALL:
        keep_history(true);
        break;
    case ACT_BACK:
    case ACT_CANCEL:
        change_panel(DRAW);
        break;
    }
}

void perform_action(int action)
{
    dirty = true;
    if (!bar_action(action) && !page_action(action)) {
        file_action(action);
    }
}


// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
