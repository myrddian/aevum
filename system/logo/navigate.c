/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "studio.h"

/* The outline names an action, not a place in the list, so a list that changes under it cannot
 * move it to another button. */
int focus;

static Control controls[MAX_CONTROLS];

static int list_now(void)
{
    Screen now;
    screen_now(&now);
    return list_controls(&now, controls);
}

/* The outlined button's index in a fresh list of count buttons, or -1. */
static int outlined(int count)
{
    for (int i = 0; i < count; i++) {
        if (controls[i].action == focus) {
            return i;
        }
    }
    return -1;
}

void focus_move(int step)
{
    int count = list_now(), i = outlined(count);
    if (i < 0) {
        i = step > 0 ? 0 : count - 1;
    } else {
        i = (i + count + step) % count;
    }
    focus = controls[i].action;
    dirty = true;
}

bool only_buttons(void)
{
    return panel == FILES || panel == CONFIRM || panel == SHELF;
}

void focus_clear(void)
{
    if (!only_buttons()) {
        focus = 0;
    }
}

void focus_check(void)
{
    if (focus && outlined(list_now()) < 0) {
        focus = 0;
        dirty = true;
    }
}

bool offered(int action)
{
    int count = list_now();
    for (int i = 0; i < count; i++) {
        if (controls[i].action == action) {
            return true;
        }
    }
    return false;
}

bool focus_press(void)
{
    if (!focus) {
        return false;
    }
    perform_action(focus);
    return true;
}

int control_under(int x, int y)
{
    int count = list_now();
    for (int i = 0; i < count; i++) {
        const Control *c = &controls[i];
        if (x >= c->x && x < c->x + c->w && y >= c->y && y < c->y + c->h) {
            return i;
        }
    }
    return -1;
}

bool click_control(int x, int y)
{
    int i = control_under(x, y);
    if (i < 0) {
        return false;
    }
    const Control *c = &controls[i];
    if (c->action == ACT_SPEED) {
        set_speed((x - c->x) * 3 / c->w); /* Walk, Cruise and Instant from left to right */
    } else {
        perform_action(c->action);
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
