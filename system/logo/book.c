/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "studio.h"

static int active_page;

void book_action(int action)
{
    if (action == ACT_PREVIOUS || action == ACT_NEXT) {
        lesson = (lesson + (action == ACT_NEXT ? 1 : BOOK_END - 1)) % BOOK_END;
        dirty = true;
        return;
    }
    if (action == ACT_LEAVE) {
        select_project(false);
        return;
    }
    if (action == ACT_KEEP) { /* the example on the paper, whichever page the Book shows */
        lesson = active_page;
        action = ACT_KEEP_EXAMPLE;
    }
    if (trial && lesson != active_page) {
        if (project->editor.modified) {
            message("Keep your edited example first, or go Back.");
            lesson = active_page;
            return;
        }
        select_project(false);
    }
    if (lesson >= LESSONS) {
        return;
    }
    if (action == ACT_KEEP_EXAMPLE) {
        const char *src = trial ? project->editor.code : example[lesson];
        if (trial) {
            select_project(false);
            if (strlen(src) + strlen(project->editor.code) + 2 > SOURCE) {
                select_project(true);
                message("No space to keep this.");
                return;
            }
        }
        keep(src);
        return;
    }
    if (!trial) {
        if (!checkpoint()) {
            return;
        }
        active_page = lesson;
        project->art = changed;
        select_project(true);
        new_project();
        strcpy(project->editor.code, example[lesson]);
    }
    change_panel(EDIT);
    if (action == ACT_TRY) {
        run(false);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
