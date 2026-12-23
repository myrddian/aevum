/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "studio.h"

bool word_book;
int word_page;
/* The example on practice paper: a page of the Book, or LESSONS plus a page of the manual. */
static int opened;

/* Show the page of the example on the paper, when it came from the Book. */
static void show_opened(void)
{
    if (opened < LESSONS) {
        lesson = opened;
    }
}

bool edited_example(void)
{
    return trial && !learning && project->editor.modified;
}

/* An example that the child changed is never swapped for another. */
static bool refuses(int source)
{
    if (source == opened || !edited_example()) {
        return false;
    }
    message("Keep your edited example first, or go Back.");
    show_opened();
    return true;
}

/* Put an example on practice paper, unless it is there already, and show its program. */
bool open_example(const char *code, int source)
{
    if (refuses(source)) {
        return false;
    }
    if (trial && source != opened) {
        select_project(false);
    }
    if (!trial) {
        if (!checkpoint()) {
            return false;
        }
        opened = source;
        project->art = changed;
        select_project(true);
        new_project();
        strcpy(project->editor.code, code);
    }
    change_panel(EDIT);
    return true;
}

void try_example(const char *code)
{
    if (open_example(code, LESSONS + manual_place())) {
        run(false);
    }
}

bool from_manual(void)
{
    return trial && !learning && opened >= LESSONS;
}

/* Back to the child's own paper, or to the page of the manual that the example came from. */
void leave_example(void)
{
    bool manual = from_manual();
    select_project(false);
    if (manual) {
        return_to_manual(opened - LESSONS);
    }
}

/* Put the example on the paper into the child's own program, with any changes. */
static bool keep_opened(void)
{
    const char *code = project->editor.code;
    select_project(false);
    if (!keep(code)) {
        select_project(true);
        message(NO_SPACE);
        return false;
    }
    return true;
}

/* Keep in the top bar opens the child's program. As the answer to the question about leaving, it
 * goes where leaving goes. */
static void keep_from_bar(void)
{
    bool asked = panel == CONFIRM, manual = from_manual();
    show_opened();
    if (!keep_opened() || !asked) {
        return;
    }
    if (manual) {
        return_to_manual(opened - LESSONS);
    } else {
        change_panel(DRAW);
    }
    message("Kept in your program. Press F2 to see it.");
}

static void keep_page(void)
{
    if (refuses(lesson)) {
        return;
    }
    if (trial && lesson == opened) {
        keep_opened();
        return;
    }
    if (trial) {
        select_project(false);
    }
    keep(example[lesson]);
}

static void turn_page(int step)
{
    if (word_book) {
        word_page = (word_page + WORD_PAGES + step) % WORD_PAGES;
    } else {
        lesson = (lesson + LESSONS + step) % LESSONS;
    }
}

void book_action(int action)
{
    if (action == ACT_PREVIOUS || action == ACT_NEXT) {
        turn_page(action == ACT_NEXT ? 1 : -1);
    } else if (action == ACT_LEAVE) {
        if (edited_example()) {
            ask(LEAVE_EXAMPLE);
        } else {
            leave_example();
        }
    } else if (action == ACT_KEEP) { /* the example on the paper, whichever page is open */
        keep_from_bar();
    } else if (word_book) {
        return;
    } else if (action == ACT_KEEP_EXAMPLE) {
        keep_page();
    } else if (open_example(example[lesson], lesson) && action == ACT_TRY) {
        run(false);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
