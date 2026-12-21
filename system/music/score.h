/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef MUSIC_SCORE_H
#define MUSIC_SCORE_H

#include <cons32_snd.h>
#include <kernel.h>

/* MUS1 game player. Initialise LIBSND once in the entry task, reserve four
 * voices, then call score_tick on each game frame. The score stays in RAM. */
#define SCORE_MAGIC 0x3153554du
#define TRACKS 4
#define STEPS 16
#define BARS 4
#define HOLD 1

typedef struct {
    uint32_t magic, bpm, bars, muted;
    uint8_t wave[TRACKS], level[TRACKS];
    uint8_t notes[TRACKS][BARS * STEPS];
} Score;

typedef struct {
    uint32_t voice[TRACKS];
    uint32_t last, fraction, pos;
    bool running;
} ScorePlayer;

static bool score_bar_valid(const uint8_t *notes)
{
    for (int i = 0; i < STEPS; i++) {
        if (notes[i] == HOLD) {
            if (!i || !notes[i - 1]) {
                return false;
            }
        } else if (notes[i] && (notes[i] < 36 || notes[i] > 95)) {
            return false;
        }
    }
    return true;
}

static bool score_valid(const Score *s)
{
    if (s->magic != SCORE_MAGIC || s->bpm < 40 || s->bpm > 240 || !s->bars || s->bars > BARS ||
        s->muted > 15) {
        return false;
    }
    for (int t = 0; t < TRACKS; t++) {
        if (s->wave[t] > 3 || s->level[t] > 15) {
            return false;
        }
        for (int b = 0; b < BARS; b++) {
            if (!score_bar_valid(&s->notes[t][b * STEPS])) {
                return false;
            }
        }
    }
    return true;
}

static bool score_load(Score *s, const char *path)
{
    return FileRead(path, (uint8_t *)s, sizeof *s) == sizeof *s && score_valid(s);
}

#ifndef SCORE_DATA_ONLY
static bool score_reserve(ScorePlayer *p)
{
    for (int t = 0; t < TRACKS; t++) {
        if (snd_voice_reserve(t, &p->voice[t])) {
            while (t) {
                snd_voice_stop(p->voice[--t]);
            }
            return false;
        }
    }
    p->running = false;
    return true;
}

static void score_silence(ScorePlayer *p)
{
    for (int t = 0; t < TRACKS; t++) {
        snd_voice_gate(p->voice[t], 0);
    }
    p->running = false;
}

static void score_note(uint32_t handle, const Score *s, int t, uint8_t note)
{
    if (note == HOLD) {
        return;
    }
    if (!note || !s->level[t]) {
        snd_voice_gate(handle, 0);
        return;
    }
    SndVoiceSpec spec = {0};
    spec.control = SND_VOICE_TRIANGLE << s->wave[t];
    spec.pulse_width = 1280;
    spec.attack_decay = s->wave[t] == 3 ? 0x03 : 0x15;
    spec.sustain_release = s->wave[t] == 3 ? 0x01 : 0x94;
    spec.volume = s->level[t] * 8;
    spec.pan = 88 + 26 * t;
    // Finish the pitch calculation before beginning the gate transition.
    int32_t result = snd_voice_freq_note(note, &spec.frequency);
    if (result || snd_voice_trigger(handle, &spec)) {
        snd_voice_gate(handle, 0);
    }
}

static void score_step(ScorePlayer *p, const Score *s)
{
    for (int t = 0; t < TRACKS; t++) {
        score_note(p->voice[t], s, t, s->muted & (1u << t) ? 0 : s->notes[t][p->pos]);
    }
}

static void score_start(ScorePlayer *p, const Score *s)
{
    p->running = true;
    p->last = TimeMs();
    p->fraction = 0;
    p->pos = 0;
    score_step(p, s);
}

/* A sixteenth lasts 15000 / BPM ms. Carry the integer remainder across beats.
 * On a slow frame resume the sounding note, even in the middle of a tie. */
static bool score_tick(ScorePlayer *p, const Score *s)
{
    if (!p->running) {
        return false;
    }
    uint32_t now = TimeMs();
    uint32_t span = s->bars * STEPS;
    uint32_t elapsed = now - p->last;
    p->last = now;
    p->fraction += (elapsed % (15000u * span)) * s->bpm;
    uint32_t advance = p->fraction / 15000u;
    if (!advance) {
        return false;
    }
    p->fraction %= 15000u;
    p->pos = (p->pos + advance) % span;
    if (advance == 1) {
        score_step(p, s);
    } else {
        for (int t = 0; t < TRACKS; t++) {
            uint32_t i = p->pos;
            while (i && s->notes[t][i] == HOLD) {
                i--;
            }
            score_note(p->voice[t], s, t, s->muted & (1u << t) ? 0 : s->notes[t][i]);
        }
    }
    return true;
}

#endif // SCORE_DATA_ONLY
#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
