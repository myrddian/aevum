/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "fixture.h"

#include <string.h>

static bool edge_is(const SndEdge *base, uint32_t delta)
{
    SndEdge actual;
    uint32_t low = base->low + delta;
    uint32_t high = base->high + (low < base->low);

    return snd_next_deadline(&actual) == OK && actual.low == low && actual.high == high;
}

/* Sets *ticks to the tracker ticks served by the time the backlog is clear. A user program traps
 * on each voice register, so 32 synth steps can take longer than one 320,000-edge tick. */
static bool check_backlog(SndEdge *origin, uint32_t *ticks)
{
    SndVoiceSpec voice = {0, 0, SND_VOICE_SAW, 0, 0xff, 0, 10, 0};
    SndEffectStep steps[16];
    uint32_t canceled = 999;
    const SndEdge last_edge = {0xffffffffu, 0xffffffffu};
    uint32_t first;
    uint32_t second;
    SndEdge next;

    for (uint32_t index = 0; index < 16; index++) {
        steps[index].offset = 0;
        steps[index].frequency = 100000 + index;
        steps[index].volume = 105;
        steps[index].gate = index != 15;
    }
    steps[15].offset = 1;
    CHECK(snd_effect_synth_at(&voice, steps, 16, 0, &last_edge, &canceled) ==
              AEVUM_DEVICE_INVALID &&
          canceled == 999);
    steps[15].offset = 0;
    TaskSleep(10);
    CHECK(snd_mod_play() == OK && snd_next_deadline(origin) == OK);
    CHECK(snd_effect_synth_at(&voice, steps, 16, 0, origin, &canceled) == OK);
    CHECK(snd_effect_synth_at(&voice, steps, 16, 0, origin, &first) == OK &&
          snd_effect_cancel(canceled) == OK);
    voice.pan = 220;
    CHECK(snd_effect_synth_at(&voice, steps, 16, 0, origin, &second) == OK &&
          (first & 63u) > (second & 63u));

    CHECK(snd_update() == PENDING && edge_is(origin, 0));
    CHECK(*AEVUM_CHANNEL_CONTROL(0) == LOOPING && *AEVUM_VOICE_CONTROL(0) == SND_VOICE_SAW &&
          *AEVUM_VOICE_PAN(0) == 10 && *AEVUM_VOICE_FREQ(0) == 100015);
    CHECK(*AEVUM_VOICE_CONTROL(1) == (SND_VOICE_SAW | 1) && *AEVUM_VOICE_PAN(1) == 220 &&
          *AEVUM_VOICE_FREQ(1) == 100014);
    CHECK(snd_update() == OK && snd_next_deadline(&next) == OK);
    *ticks = (next.low - origin->low) / 320000u;
    CHECK((*ticks == 1 || *ticks == 2) && edge_is(origin, *ticks * 320000u));
    CHECK(*AEVUM_VOICE_CONTROL(1) == SND_VOICE_SAW && *AEVUM_VOICE_FREQ(1) == 100015);
    return true;
}

static bool check_pause(const SndEdge *origin, uint32_t ticks, SndSamplePlay *play)
{
    SndModPosition before;
    SndModPosition paused;
    SndModPosition resumed;
    uint32_t effect;
    SndEdge after;

    CHECK(snd_mod_position(&before) == OK && before.order == 0 && before.row == 0 &&
          before.tick == ticks && before.speed == 6 && before.bpm == 125);
    CHECK(snd_effect_sample(play, 0, 0, &effect) == OK && snd_sample_free(play->sample) == BUSY);
    CHECK(snd_mod_pause() == OK && *AEVUM_CHANNEL_CONTROL(0) == 0);
    CHECK(snd_update() == OK && *AEVUM_CHANNEL_CONTROL(4) == LOOPING && *AEVUM_CHANNEL_PAN(4) == 240);
    CHECK(snd_mod_position(&paused) == OK && paused.state == SND_MOD_PAUSED);
    before.state = SND_MOD_PAUSED;
    CHECK(memcmp(&before, &paused, sizeof(before)) == 0);
    CHECK(snd_next_deadline(&after) == PENDING);
    TaskSleep(30);
    CHECK(snd_mod_resume() == OK && *AEVUM_CHANNEL_CONTROL(0) == LOOPING);
    CHECK(snd_next_deadline(&after) == OK && after.low - origin->low >= (ticks + 1) * 320000u);
    CHECK(snd_mod_position(&resumed) == OK && resumed.state == SND_MOD_PLAYING);
    before.state = SND_MOD_PLAYING;
    CHECK(memcmp(&before, &resumed, sizeof(before)) == 0);
    CHECK(snd_mod_jump(1) == OK && *AEVUM_CHANNEL_CONTROL(0) == 0 &&
          *AEVUM_CHANNEL_CONTROL(4) == LOOPING);
    CHECK(snd_wait(&after) == OK && snd_update() == OK);
    CHECK(snd_mod_position(&resumed) == OK && resumed.order == 1);
    CHECK(snd_mod_stop() == OK && *AEVUM_CHANNEL_CONTROL(4) == LOOPING);
    CHECK(snd_effect_cancel(effect) == OK && *AEVUM_CHANNEL_CONTROL(4) == 0);
    CHECK(snd_effect_cancel(effect) == AEVUM_DEVICE_INVALID);
    return true;
}

bool check_transport(void)
{
    const uint8_t pcm[8] = {100, 100, 100, 100, 156, 156, 156, 156};
    SndSamplePlay play = {0, 0, 8, 0, 8, 65536, 100, 240, 0};
    SndEdge origin = {123, 456};
    uint32_t ticks;

    CHECK(snd_next_deadline(&origin) == PENDING && origin.low == 123 && origin.high == 456);
    CHECK(snd_sample_upload(pcm, sizeof(pcm), SND_SAMPLE_S8, &play.sample) == OK);
    CHECK(load_score(SCORE));
    CHECK(check_backlog(&origin, &ticks) && check_pause(&origin, ticks, &play));
    CHECK(snd_mod_unload() == OK && snd_sample_free(play.sample) == OK);
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
