/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "media.h"

static bool running;

int comma_value(Parser *p)
{
    if (!take(p, ',')) {
        fail(p, "Expected comma");
        return 0;
    }
    return expression(p);
}

bool coordinate(Parser *p, int value)
{
    if (value < -32768 || value > 32767) {
        fail(p, "Coordinate out of range");
        return false;
    }
    return true;
}

int media_function(Parser *p)
{
    static const char *names[] = {"", "RGB", "KEY", "TAP", "JOY", "SPRITEX", "SPRITEY"};
    char c = upper(peek(p));
    for (int i = RGB_VALUE; i <= SPRITE_Y; i++) {
        if (c == names[i][0]) {
            Parser trial = *p;
            if (keyword(&trial, names[i]) && peek(&trial) == '(') {
                *p = trial;
                return i;
            }
        }
    }
    return GROUP;
}

int media_value(Parser *p, int kind)
{
    if (kind == RGB_VALUE) {
        unsigned r = expression(p);
        unsigned g = comma_value(p);
        unsigned b = comma_value(p);
        if ((r | g | b) > 255) {
            fail(p, "Bad RGB component");
            return 0;
        }
        return (r << 16) | (g << 8) | b;
    }
    if (kind == SPRITE_X || kind == SPRITE_Y) {
        return sprite_coord(p, expression(p), kind == SPRITE_Y);
    }
    return controls_read(p, kind);
}

static void dispatch(Parser *p, MediaCommand command)
{
    if (!running) {
        fail(p, "Media commands need a program");
    } else if (command == SCREEN) {
        screen_command(p);
    } else if (command == MUSIC) {
        music_command(p);
    } else if (command == SOUND) {
        sound_command(p);
    } else if (!screen_active()) {
        fail(p, "Expected SCREEN 640,480");
    } else if (command == SPRITE) {
        sprite_command(p);
    } else if (command == POSITION || command == MOVE) {
        position_command(p, command == MOVE);
    } else {
        drawing_statement(p, command);
    }
}

bool media_statement(Parser *p)
{
    static const char *names[] = {"SCREEN", "MUSIC",  "SOUND", "SPRITE", "POSITION", "MOVE",
                                  "FLIP",   "PAPER",  "INK",   "FILL",   "PLOT",     "BOX",
                                  "LINE",   "COPPER", "AT",    "RAINBOW"};
    char c = upper(peek(p));
    for (int i = SCREEN; i <= RAINBOW; i++) {
        if (names[i][0] == c) {
            Parser trial = *p;
            // Preserve assignments such as line=10 and paper=2 during a game.
            if (keyword(&trial, names[i]) && peek(&trial) != '=') {
                *p = trial;
                dispatch(p, i);
                return true;
            }
        }
    }
    return false;
}

void media_start(Parser *p)
{
    running = true;
    controls_reset();
    screen_restore(p);
    if (!p->error) {
        sound_restore(p);
    }
}

void media_stop(bool pause)
{
    running = false;
    sound_close(pause);
    screen_close(pause);
    controls_reset();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
