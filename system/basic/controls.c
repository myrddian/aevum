/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "media.h"

#include <string.h>

typedef struct {
    uint32_t buttons;
    int x, y;
} Pad;

static Pad pads[4];
static bool held[512];
static bool pressed[512];

void controls_reset(void)
{
    memset(pads, 0, sizeof pads);
    memset(held, 0, sizeof held);
    memset(pressed, 0, sizeof pressed);
}

void controls_event(uint32_t event)
{
    unsigned type = event >> 24;
    unsigned slot = (event >> 20) & 15;
    unsigned key = event & 65535;
    bool down = (event & 65536) != 0;
    if (type == 1 && key < 512) {
        if (down && !held[key]) {
            pressed[key] = true;
        }
        held[key] = down;
    }
    if (slot >= 4) {
        return;
    }
    Pad *pad = &pads[slot];
    if (type == 4 && (event & 255) < 32) {
        unsigned mask = 1u << (event & 31);
        pad->buttons = down ? pad->buttons | mask : pad->buttons & ~mask;
    } else if (type == 5) {
        unsigned axis = (event >> 16) & 15;
        if (axis == 0) {
            pad->x = (int16_t)key;
        } else if (axis == 1) {
            pad->y = (int16_t)key;
        }
    } else if (type == 6) {
        memset(pad, 0, sizeof *pad);
    }
}

static int key_code(Parser *p)
{
    static const char *names[] = {"LEFT", "RIGHT", "UP", "DOWN", "SPACE", "ENTER"};
    static const int codes[] = {80, 79, 82, 81, 44, 40};
    for (int i = 0; i < 6; i++) {
        if (keyword(p, names[i])) {
            return codes[i];
        }
    }
    return expression(p);
}

static int joystick(Parser *p)
{
    int n = expression(p);
    if ((unsigned)n >= 4 || !take(p, ',')) {
        fail(p, "Expected JOY(0-3,button)");
        return 0;
    }
    Pad *pad = &pads[n];
    if (keyword(p, "LEFT")) {
        return pad->x < -12000 || (pad->buttons & (1u << 13));
    }
    if (keyword(p, "RIGHT")) {
        return pad->x > 12000 || (pad->buttons & (1u << 14));
    }
    if (keyword(p, "UP")) {
        return pad->y < -12000 || (pad->buttons & (1u << 11));
    }
    if (keyword(p, "DOWN")) {
        return pad->y > 12000 || (pad->buttons & (1u << 12));
    }
    int button = keyword(p, "FIRE") ? 0 : expression(p);
    if ((unsigned)button >= 32) {
        fail(p, "Bad button");
        return 0;
    }
    return (pad->buttons >> button) & 1;
}

int controls_read(Parser *p, int kind)
{
    if (kind == JOYSTICK) {
        return joystick(p);
    }
    int key = key_code(p);
    if ((unsigned)key >= 512) {
        fail(p, "Bad key");
        return 0;
    }
    if (kind == HELD_KEY) {
        return held[key];
    }
    bool tapped = pressed[key];
    pressed[key] = false;
    return tapped;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
