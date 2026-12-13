/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "paint.h"
#include "targets.h"

#define PROGRESS PATH "LEARN.DAT"

bool learning, solved;
static int stage, complete, hints, old_speed;
static bool recorded;

static void start(void)
{
    new_project();
    set_target(stage);
    hints = 0;
    solved = false;
    say(games[stage].goal, true);
    message(stage ? "Trace the dots. Hint helps if you get stuck."
                  : "Type FD 60 and press Enter. Watch your turtle!");
}

void learn(void)
{
    if (trial || vm.depth || !checkpoint()) {
        return;
    }
    int n;
    if (FileRead(PROGRESS, (uint8_t *)&n, sizeof n) == sizeof n && n >= 0 && n <= CHALLENGES) {
        complete = n;
    }
    stage = complete == CHALLENGES ? 0 : complete;
    old_speed = speed;
    project->art = changed;
    select_project(true);
    learning = true;
    start();
}

static void leave(void)
{
    learning = solved = false;
    speed = old_speed;
    select_project(false);
}

void coach_action(int index)
{
    if (index == 0) {
        leave();
    } else if (index == 1) {
        change_panel(DRAW);
        hints = (hints + 1) % 3;
        message(hints == 1   ? "Click Hint again for the code."
                : hints == 2 ? "Try typing that line. Hint hides it."
                             : "Hints hidden.");
    } else if (index == 2) {
        reset_drawing();
        project->draft[0] = 0;
        project->cursor = 0;
        message("Fresh paper. Up recalls your last command.");
    } else if (index == 3) {
        change_panel(panel == EDIT ? DRAW : EDIT);
    } else if (!solved) {
        message("Finish the dotted path first. Try Hint.");
    } else if (++stage == CHALLENGES) {
        leave();
        message("Six pictures complete! Try a new design of your own.");
    } else {
        start();
    }
}

void coach_check(void)
{
    int state = check_target();
    solved = state == ON_TARGET;
    if (solved) {
        if (complete <= stage) {
            complete = stage + 1;
        }
        recorded = storage() && !FileWrite(PROGRESS, (uint8_t *)&complete, sizeof complete);
        message(recorded ? "You did it! Press Enter to continue."
                         : "Solved! Disk full? Progress could not be saved.");
    } else if (state == WRONG_COLOUR) {
        message(stage == 5 ? "Try Retry, then SETPC 3 for green lines."
                           : "Use a different colour from the paper.");
    } else if (state == EXTRA_INK) {
        message(stage == 2 ? "Keep the gap clear. Retry and lift with PU."
                           : "Some ink went past the dots. Try Retry.");
    } else if (state == EMPTY) {
        message(sheet->t.pen == 0 ? "Your pen is up. Try PD to draw."
                                  : "Follow the dots. Hint shows a way to start.");
    } else if (stage == 0 && !sheet->t.x && !sheet->t.angle && sheet->t.y > 0 &&
               sheet->t.y < 60000 && hits == pixel(sheet->t.y) + 1) {
        char line[56] = "A little farther! Try FD ";
        format(60000 - sheet->t.y, line + strlen(line));
        message(line);
    } else if (stage == 1 && hits == 61 && sheet->t.y == 60000) {
        message(sheet->t.angle == 90000 ? "Now go forward 80." : "Turn right with RT 90.");
    } else {
        message("Partway there! Trace the remaining dots.");
    }
}

void coach_bar(void)
{
    text(12, 8, "Back", 7, 1);
    text(92, 8, "Hint", 10, 1);
    text(168, 8, "Retry", 7, 1);
    text(260, 8, panel == EDIT ? "Paper" : "Editor", 7, 1);
    tile(376, 3, 96, stage == CHALLENGES - 1 ? "Finish" : "Next", solved ? 11 : 13, false);
}

void coach_draw(void)
{
    for (int i = 0; i < total; i += 5) {
        int p = targets[i];
        if (!(sheet->marks[p / 8] & (1 << (p & 7)))) {
            box(p % WIDTH - 1, 31 + p / WIDTH, 3, 3, sheet->t.paper == 12 ? 2 : 12);
        }
    }
    box(0, 32, WIDTH, 54, 1);
    digits(16, 38, (stage + 1) * UNIT, 10, 1);
    text(32, 38, "/ 6", 13, 1);
    text(76, 38, games[stage].name, 11, 1);
    text(16, 60, games[stage].goal, 7, 1);
    for (int i = 0; i < CHALLENGES; i++) {
        box(332 + i * 22, 42, 16, 7, i < complete ? 11 : i == stage ? 10 : 13);
    }
    box(8, 282, 464, 48, 1);
    box(60, 296, 360, 5, 13);
    box(60, 296, hits * 360 / total, 5, solved ? 11 : 12);
    if (solved) {
        text(60, 307, "Perfect match! Press Enter to continue.", 11, 1);
    } else if (hints) {
        text(16, 307, hints == 1 ? games[stage].tip : games[stage].example, 10, 1);
    } else {
        text(60, 307, "Fill the dots. Click Hint twice for code.", 7, 1);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
