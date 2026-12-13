/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "studio.h"

const int *menu_positions(void)
{
    static const int normal[] = {0, 52, 104, 172, 248, 324, 416, 480};
    static const int sample[] = {0, 84, 160, 244, 368, 480};
    return trial ? sample : normal;
}

void menu_click(int x)
{
    const int *positions = menu_positions();
    for (int i = 0; i < (trial ? 5 : 7); i++) {
        if (x < positions[i + 1]) {
            toolbar(i < 5 ? i : i + 4);
            return;
        }
    }
}

static void menu(int i)
{
    if (learning && i < 5) {
        if (!vm.depth) {
            coach_action(i);
        }
        return;
    }
    if (!vm.depth && !trial && (i == 9 || i == 10)) {
        if (i == 9) {
            gallery();
        } else {
            learn();
        }
        return;
    }
    if (vm.depth) {
        return;
    }
    if (i == 4) {
        inspect = !inspect;
        dirty = true;
    } else if (i == 0) {
        if (trial) {
            book_action(4);
        } else {
            file_menu(FILES);
        }
    } else if (i == 1) {
        change_panel(panel == BOOK ? DRAW : BOOK);
    } else if (i == 2) {
        change_panel(panel == EDIT ? DRAW : EDIT);
    } else if (i == 3 && trial) {
        book_action(3);
    } else if (i == 3) {
        choice = project->entries ? project->entries - 1 : 0;
        change_panel(HISTORY_VIEW);
    }
}

void toolbar(int i)
{
    if (i == 6 && !trial && !vm.depth && panel == DRAW && !project->draft[0] &&
        !project->editor.code[0]) {
        lesson = SPIRAL_LESSON;
        change_panel(BOOK);
    }
    if (!vm.depth && panel == BOOK && (i == 5 || i == 6)) {
        if (lesson < LESSONS) {
            book_action(5);
            if (panel == EDIT) {
                run(i == 6);
            }
        }
        return;
    }
    if (i == 5) {
        run(false);
        return;
    }
    if (i == 6) {
        run(true);
        return;
    }
    if (i == 7) {
        stop_run();
        return;
    }
    if (i == 8) {
        reset_drawing();
        return;
    }
    menu(i);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
