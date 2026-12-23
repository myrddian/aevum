/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// MUSIC. A four-voice piano roll and a standalone game score player.
#include <aevum.h>
#include <aevum_gui.h>
#include <string.h>
#include "score.h"
#include "../include/aevum_block.h"

#define WIDTH 488
#define HEIGHT 596
#define GRID_X 64
#define GRID_Y 140
#define COL 26
#define ROW 16
#define KEYS 24
#define HISTORY 16

static GuiWindow window;
static Score song, saved;
static ScorePlayer player;
static U32 audition, heard_at, stamp;
static Bool listening, exists, confirm, dragging;
static I32 track, bar, cursor, pitch = 60, low = 48;
static I32 mx = -1, my = -1, anchor, held_pitch;
static const U8 *path = "/WORK/TUNE.MUS";
static const U8 *notice = "READY";
static const U8 *wave_names[] = {"TRI", "SAW", "PULSE", "NOISE"};
static const U8 *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static U8 colours[] = {10, 12, 14, 11};

#include "transport.HC"
#include "edit.HC"
#include "input.HC"
#include "render.HC"

static U0 Starter()
{
    static const U8 melody[] = {
        64, 1, 67, 0, 69, 1, 67, 64, 62, 1, 60, 0, 64, 1, 1, 0,
        62, 1, 65, 0, 67, 1, 65, 62, 59, 1, 55, 0, 60, 1, 1, 0
    };
    static const U8 bass[] = {36, 43, 45, 40, 41, 36, 43, 43};
    static const U8 harmony[] = {52, 55, 57, 55, 53, 57, 59, 55};

    song.bars = 2;
    memcpy(song.notes[0], melody, sizeof(melody));
    for (I32 i = 0; i < 8; i++) {
        song.notes[1][4 * i] = bass[i];
        song.notes[1][4 * i + 1] = HOLD;
        song.notes[1][4 * i + 2] = HOLD;
        song.notes[2][4 * i + 2] = harmony[i];
        song.notes[3][4 * i] = i & 1 ? 64 : 42;
        song.notes[3][4 * i + 2] = 85;
    }
}

static Bool Load(Bool create, Bool example)
{
    KFileStat stat;
    I32 result = FileStat(path, &stat);
    if (result == KERR_NOT_FOUND) {
        if (!create) {
            return false;
        }
        song.magic = SCORE_MAGIC;
        song.bpm = 120;
        song.bars = 1;
        song.wave[0] = 2;
        song.wave[2] = 1;
        song.wave[3] = 3;
        song.level[0] = 8;
        song.level[1] = 13;
        song.level[2] = 5;
        song.level[3] = 5;
        if (example) {
            Starter();
        }
        return true;
    }
    if (result || stat.is_dir || !score_load(&song, path)) {
        return false;
    }
    exists = true;
    stamp = stat.stamp;
    return true;
}

static I32 Edit()
{
    Bool dirty = true;
    U32 event;

    for (;;) {
        U32 next = playhead;
        if (playing && next != position) {
            position = next;
            if (!dragging) {
                bar = position / STEPS;
            }
            dirty = true;
        }
        I32 got = gui_poll(&window, &event);
        if (got < 0) {
            return got;
        }
        if (got) {
            Bool changed = false;
            if (!Input(event, &changed)) {
                return 0;
            }
            if (changed && transport_only && prepared_bar == drawn_bar) {
                controls_dirty = true;
            } else if (changed) {
                prepared_bar = -1;
                drawn_bar = -1;
            }
            if (changed && !Publish()) {
                return KERR_IO;
            }
            dirty = changed || dirty;
        }
        // Publish transport feedback with the note. Waiting for an empty
        // input queue here needlessly delays the first playhead patch.
        if (dirty && (!got || controls_dirty)) {
            U8 *page = gui_pixels(&window);
            if (!page) {
                return KERR_NOT_FOUND;
            }
            I32 result = Draw(page);
            if (result && result != KERR_BUSY) {
                return result;
            }
            if (result) {
                prepared_bar = -1;
                drawn_bar = -1;
            }
            dirty = result != 0;
            // The desktop may take several patches in one turn, and then only the last is seen. When
            // the roll is behind the player, let it draw this step before the next one follows.
            if (playing) {
                TaskSleep(10);
            }
        } else if (!got) {
            TaskSleep(10);
        }
    }
}

static U0 Editor()
{
    if (gui_open(&window, "Music   Piano roll", WIDTH, HEIGHT)) {
        Print("Start MUSIC in a GUI shell or use music -play file.MUS\n");
        TaskExit(1);
    }
    I32 result = Edit();
    while (gui_close(&window) == KERR_BUSY) {
        TaskSleep(10);
    }
    TaskExit(result == 0 || result == KERR_NOT_FOUND ? 0 : 2);
}

static I32 Listen()
{
    Print("Playing %s. Q to stop.\n", path);
    score_start(&player, &song);
    for (;;) {
        score_tick(&player, &song);
        while (EventAvail()) {
            U32 e = GetEvent();
            U32 key = e & 65535;
            if ((e >> 24) == 7 && (key == 'q' || key == 'Q' || key == 3)) {
                return 0;
            }
        }
        TaskSleep(10);
    }
}

I32 main(I32 argc, U8 **argv)
{
    Bool play = argc > 1 && !strcmp(argv[1], "-play");
    if (play ? argc != 3 : argc > 2) {
        Print("usage: MUSIC [file.MUS] or MUSIC -play file.MUS\n");
        return 1;
    }
    if (argc > 1) {
        path = argv[argc - 1];
    }
    if (!Load(!play, argc == 1)) {
        Print("Cannot read MUS1 score %s\n", path);
        return 1;
    }
    saved = song;
    if (snd_init()) {
        Print("Sound device unavailable. Quit the other player first.\n");
        return 1;
    }
    I32 result = 1;
    if (score_reserve(&player)) {
        result = play ? Listen() : Studio();
    }
    snd_shutdown();
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
