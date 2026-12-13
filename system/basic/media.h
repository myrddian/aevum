/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_BASIC_MEDIA_H
#define CONS32_BASIC_MEDIA_H

#include "basic.h"
#include <cons32_scene2.h>

enum { GROUP, RGB_VALUE, HELD_KEY, TAP_KEY, JOYSTICK, SPRITE_X, SPRITE_Y };
typedef enum {
    SCREEN,
    MUSIC,
    SOUND,
    SPRITE,
    POSITION,
    MOVE,
    FLIP,
    PAPER,
    INK,
    FILL,
    PLOT,
    BOX,
    LINE,
    COPPER,
    AT_LINE,
    RAINBOW
} MediaCommand;

enum { WIDTH = 640, HEIGHT = 480, SLOTS = 16, TILES_PER_SLOT = 16 };

int media_function(Parser *p);
int media_value(Parser *p, int kind);
bool media_statement(Parser *p);
int comma_value(Parser *p);
bool coordinate(Parser *p, int value);
void media_start(Parser *p);
void media_stop(bool pause);

void controls_event(uint32_t event);
void controls_reset(void);
int controls_read(Parser *p, int kind);

void sound_update(Parser *p);
void sound_close(bool pause);
void sound_restore(Parser *p);
void music_command(Parser *p);
void sound_command(Parser *p);

bool screen_active(void);
void screen_restore(Parser *p);
void screen_close(bool pause);
void screen_command(Parser *p);
void drawing_statement(Parser *p, MediaCommand command);
void copper_statement(Parser *p, CoreContext ctx, MediaCommand command);
bool copper_restore(CoreContext ctx);
void copper_reset(void);

void sprite_command(Parser *p);
void position_command(Parser *p, bool relative);
int sprite_coord(Parser *p, int slot, bool y);
void sprites_reset(void);
void sprites_restore(void);
bool sprites_sync(CoreContext ctx, CoreResource tiles, SceneId scene);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
