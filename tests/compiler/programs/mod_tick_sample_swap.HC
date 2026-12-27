/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// expect: 0x600D
// with: ../../../system/libsnd/mod_parse.c
// with: ../../../system/libsnd/mod_period.c
// with: ../../../system/libsnd/mod_effects.c
// with: ../../../system/libsnd/mod_tick.c
// with: ../../../system/libsnd/mod_channels.c
// with: units/mod_device_fixture.c
#include "mod_replay_fixture.h"
#include <aevum_compact.h>

static U8 Data[1084 + 1024 + 320 + 32];
static ModSong Song;

static U0 WaitEdges(U32 edges)
{
    *AEVUM_TIMER_PERIOD(0) = edges;
    while (*AEVUM_TIMER_EXPIRED(0) == 0) {
    }
}

// Points played since the segment at `start`.
static U32 Position(U32 start)
{
    return *AEVUM_COMPACT_CURRENT(0) - start;
}

static U0 Score()
{
    U8 *pattern = Data + 1084;

    ModFixture(Data, "4CHN", 1);
    ModFixtureWord(Data + 42, 160);
    ModFixtureWord(Data + 46, 100);
    ModFixtureWord(Data + 48, 60);
    ModFixtureWord(Data + 72, 16);
    ModFixtureWord(Data + 78, 16);
    Data[45] = 64;
    Data[75] = 32;
    ModFixtureCell(pattern, 1, 428, 9, 1);
    ModFixtureCell(pattern + 4, 0, 0, 0xF, 2);
    ModFixtureCell(pattern + 16, 2, 0, 0, 0);
    ModFixtureCell(pattern + 32, 0, 0, 0xE, 0x91);
}

I32 main()
{
    U32 position;

    Score();
    if (!ModParse(&Song, Data, sizeof(Data))) {
        return 1;
    }
    ModLoadSamples(&Song, Data);
    ModStart(&Song);
    ModTick(&Song);
    // 901 begins at byte 256 and queues the full loop from byte 200.
    if (*AEVUM_CHANNEL_CONTROL(0) != 1 || *AEVUM_COMPACT_NEXT_START(0) != 200 ||
        *AEVUM_COMPACT_NEXT_END(0) != 319) {
        return 2;
    }
    WaitEdges(480000);
    ModTick(&Song);
    position = Position(200);
    ModTick(&Song);
    // A new instrument with no note leaves the current sample running to its loop end.
    if (position < 40 || *AEVUM_COMPACT_NEXT_START(0) != 320 ||
        Position(200) < position) {
        return 3;
    }
    WaitEdges(130000);
    if ((*AEVUM_COMPACT_CONTROL(0) & AEVUM_CHANNEL_PLAY) == 0 || Position(320) >= 32) {
        return 4;
    }
    ModTick(&Song);
    ModTick(&Song);
    WaitEdges(20000);
    if (Position(320) < 8) {
        return 5;
    }
    ModTick(&Song);
    return Position(320) < 4 ? 0x600D : 6;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
