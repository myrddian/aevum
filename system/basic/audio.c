/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "media.h"

#include <cons32_snd.h>
#include <string.h>

static bool opened;
static char song[MAX_INPUT + 1];

void sound_close(bool pause)
{
    if (opened) {
        snd_shutdown();
        opened = false;
    }
    if (!pause) {
        song[0] = 0;
    }
}

static bool ensure_audio(Parser *p)
{
    if (!opened && snd_init()) {
        fail(p, "Sound unavailable");
        return false;
    }
    opened = true;
    return true;
}

void sound_update(Parser *p)
{
    if (opened && snd_update() < 0) {
        fail(p, "Sound playback failed");
    }
}

void sound_restore(Parser *p)
{
    if (!song[0] || !ensure_audio(p)) {
        return;
    }
    uint32_t omitted = 0;
    int status = snd_mod_load_begin(song);
    if (!status) {
        do {
            status = snd_mod_load_step(&omitted);
        } while (status == CONS32_DEVICE_PENDING);
    }
    if (status || omitted || snd_mod_play()) {
        fail(p, "Cannot play MOD");
    }
}

void music_command(Parser *p)
{
    bool stop = keyword(p, "STOP");
    char path[MAX_INPUT + 1];
    if (!stop) {
        string_expression(p, path);
        if (!p->error && !path[0]) {
            fail(p, "Expected MOD file");
        }
    }
    if (!finished(p)) {
        return;
    }
    if (song[0]) {
        snd_mod_stop();
        snd_mod_unload();
        song[0] = 0;
    }
    if (!stop) {
        strcpy(song, path);
        sound_restore(p);
    }
}

void sound_command(Parser *p)
{
    bool zap = string_start(p);
    int note = 88;
    int ms = 175;
    if (zap) {
        char name[MAX_INPUT + 1];
        string_expression(p, name);
        Parser effect = {name, NULL};
        if (!p->error && (!keyword(&effect, "ZAP") || peek(&effect))) {
            fail(p, "Unknown sound");
        }
    } else {
        note = expression(p);
        if (take(p, ',')) {
            ms = expression(p);
        }
    }
    if (!finished(p) || !ensure_audio(p)) {
        return;
    }
    uint32_t first, last, handle;
    if (ms < 1 || ms > 10000 || snd_voice_freq_note(note, &first) ||
        snd_voice_freq_note(zap ? 52 : note, &last)) {
        fail(p, "Bad note or duration");
        return;
    }
    unsigned duration = ms * 16000u;
    SndVoiceSpec voice = {first, 1024, SND_VOICE_PULSE, 0x03, 0x92, 144, 128, 0};
    SndEffectStep steps[] = {
        {0, first, 144, 1}, {duration / 3, last, 128, 1}, {duration, last, 128, 0}};
    if (snd_effect_synth(&voice, steps, 3, 2, &handle)) {
        fail(p, "Cannot play sound");
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
