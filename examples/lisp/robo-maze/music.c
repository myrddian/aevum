/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "music.h"
#include "audio/score.h"
#include "bass.h"

#include <cons32_snd.h>
#include <kernel.h>
#include <stddef.h>

#define SCORE_GAIN 212u

static const char *paths[] = {
    "/DEMO/LISP/RMCLOCK.MOD",
    "/DEMO/LISP/RMGLASS.MOD",
    "/DEMO/LISP/RMARC.MOD",
    "/DEMO/LISP/RMTITLE.MOD",
};
static enum RmScore playing = RM_SCORE_COUNT;
static const char *names[] = {"Clockwork Courier", "Glass Relay", "Arc Furnace", "Raster Bloom"};
static bool opened, muted;
static uint32_t last_service;
static int32_t port = -1;
enum { MUTE = RM_SCORE_COUNT, CUE };

static void stop_track(void)
{
    if (playing != RM_SCORE_COUNT) {
        rm_bass_stop();
        snd_mod_stop();
        snd_mod_unload();
        playing = RM_SCORE_COUNT;
    }
}

static void play(enum RmScore track)
{
    if (!opened || track == playing) {
        return;
    }
    stop_track();
    if (snd_mod_load_begin(paths[track]) != CONS32_DEVICE_OK) {
        return;
    }
    uint32_t omitted = 0;
    Cons32DeviceStatus status;
    do {
        status = snd_mod_load_step(&omitted);
    } while (status == CONS32_DEVICE_PENDING);
    if (status == CONS32_DEVICE_OK) {
        if (omitted == 0 && snd_mod_play() == CONS32_DEVICE_OK) {
            playing = track;
            rm_bass_start();
        } else {
            snd_mod_unload();
        }
    }
}

bool rm_audio_active(void)
{
    return opened;
}

void rm_audio_open(void)
{
    if (!opened && snd_init() == CONS32_DEVICE_OK) {
        opened = true;
        snd_set_master(SCORE_GAIN, SCORE_GAIN);
    }
}

static void update_score(void)
{
    Cons32DeviceStatus status = snd_update();
    if (playing == RM_SCORE_COUNT) {
        return;
    }
    /* A graphics hold revokes this task's sequencer jobs. LIBSND stops the
     * tracker on reconciliation. Restart both parts on one beat. */
    if (status == CONS32_DEVICE_REFUSED) {
        SndModPosition position;
        if (snd_mod_position(&position) == CONS32_DEVICE_OK && position.state == SND_MOD_STOPPED) {
            rm_bass_stop();
            if (snd_mod_play() != CONS32_DEVICE_OK) {
                stop_track();
                return;
            }
            rm_bass_start();
        }
    }
    rm_bass_tick(playing);
}

void rm_audio_service(void)
{
    if (opened && port < 0) {
        uint32_t now = TimeEdges();
        if (now - last_service >= 80000u) {
            /* Let the hardware clock the queued notes between 5 ms refills. */
            last_service = now;
            update_score();
        }
    }
}

void rm_audio_close(void)
{
    if (opened && port < 0) {
        stop_track();
        snd_shutdown();
        opened = false;
        muted = false;
    }
}

static void command(uint32_t type)
{
    if (type < RM_SCORE_COUNT) {
        play(type);
    } else if (type == MUTE) {
        muted = !muted;
        uint32_t level = muted ? 0 : SCORE_GAIN;
        snd_set_master(level, level);
    } else if (!muted && rm_score_effect(type - CUE)) {
        update_score();
    }
}

static void send_command(uint32_t type)
{
    if (!opened) {
        return;
    }
    if (port < 0) {
        command(type);
    } else {
        KMessage msg = {0};
        msg.type = type;
        MsgSend(port, &msg, type >= CUE ? NULL : &msg);
    }
}

void rm_audio_title(void)
{
    send_command(RM_TITLE);
}

void rm_audio_floor(uint32_t floor)
{
    if (floor != 0) {
        send_command((floor - 1u) % RM_TITLE);
    }
}

void rm_audio_event(int32_t event)
{
    if (event >= 0) {
        send_command(CUE + event);
    }
}

void rm_audio_mute(void)
{
    send_command(MUTE);
}

/* Compact has no timed sample sequencer. Keep LIBSND on the entry task
 * and wake once per scheduler tick, independently of Lisp and scanout.
 * Only track changes and mute need a reply before drawing the HUD. */
int rm_audio_run(void (*game)(void))
{
    port = PortCreate(NULL);
    if (port < 0) {
        return -1;
    }
    rm_audio_open();
    int32_t child = opened ? TaskSpawnFn(game, "workshop", TASK_INTERACTIVE, 4) : -1;
    if (child < 0) {
        PortClose(port);
        port = -1;
        return -1;
    }
    KTaskInfo info = {0};
    int32_t owner = TaskId();
    while (TaskInfo(child, &info) == 0 && info.parent == owner) {
        KMessage msg;
        if (!MsgReceive(port, &msg, MSG_POLL)) {
            if (msg.sender == child) {
                command(msg.type);
            }
            if (msg.token) {
                MsgReply(msg.token, &msg);
            }
        }
        if (playing != RM_SCORE_COUNT) {
            update_score();
        }
        TaskSleep(10);
    }
    PortClose(port);
    port = -1;
    rm_audio_close();
    int result = info.parent == owner ? TaskWait(child) : 1;
    return result < 0 ? 1 : result;
}

const char *rm_track_name(void)
{
    return playing == RM_SCORE_COUNT ? "No signal" : muted ? "Muted" : names[playing];
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
