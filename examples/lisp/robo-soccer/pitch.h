/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef DEMO_ROBO_SOCCER_PITCH_H
#define DEMO_ROBO_SOCCER_PITCH_H

#include "ui.h"

#include "pitch-art.h"

#define SCENE_X 56
#define SCENE_Y 111
#define SCENE_WIDTH 272u
#define SCENE_HEIGHT 184u

/* The two renderers share the ball and robot coordinates and the V1 sprite order. */
static bool sprite(uint32_t slot, int32_t x, int32_t y, uint32_t tile, uint32_t size);

static int32_t to_px(int32_t coordinate)
{
    return coordinate * 3 / (25 * SOCCER_UNIT);
}

static bool robot(const SoccerRobot *robot, uint32_t slot, uint32_t art)
{
    int32_t x = 136 + to_px(robot->position.x), y = 92 + to_px(robot->position.y);
    return sprite(slot, x + robot->heading.x / 16, y + robot->heading.y / 16, SOCCER_ART_NOSE, 1) &&
           sprite(2 + slot, x, y, art, 4);
}

static bool stage_players(const SoccerMatch *match)
{
    return sprite(0, 136 + to_px(match->ball.x), 92 + to_px(match->ball.y), SOCCER_ART_BALL, 2) &&
           robot(&match->robot[0], 1, SOCCER_ART_MINT) &&
           robot(&match->robot[1], 2, SOCCER_ART_CORAL);
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
