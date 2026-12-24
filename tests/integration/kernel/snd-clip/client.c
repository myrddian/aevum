/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <aevum_snd.h>
#include <kernel.h>

#define OK AEVUM_DEVICE_OK
#define CHECK(test) do { if (!(test)) { Print("snd-clip line %d\n", __LINE__); return false; } } while (0)

static const SndVoiceSpec patch = {12000, 0x600, SND_VOICE_PULSE, 0, 0xf0, 128, 128, 0};
static SndSynthEvent events[] = {{320000, SND_SYNTH_FREQUENCY, 36000},
                                 {1280000, SND_SYNTH_GATE, 0}};

static SndEdge after(SndEdge start, uint32_t delta)
{
    SndEdge result = {start.low + delta, start.high + (start.low + delta < start.low)};
    return result;
}

static bool reject_invalid(void)
{
    SndEdge origin;
    SndSynthClip clip = {patch, events, 2, 2};
    uint32_t handle = 0x12345678u;

    CHECK(snd_time(&origin) == OK);
    events[1] = (SndSynthEvent){320000, SND_SYNTH_GATE, 0};
    CHECK(snd_synth_clip_at(&clip, 0, &origin, &handle) == AEVUM_DEVICE_INVALID);
    events[1] = (SndSynthEvent){1280000, SND_SYNTH_VOLUME, 0};
    CHECK(snd_synth_clip_at(&clip, 0, &origin, &handle) == AEVUM_DEVICE_INVALID);
    events[1] = (SndSynthEvent){1280000, SND_SYNTH_GATE, 0};
    CHECK(handle == 0x12345678u && snd_next_deadline(&origin) == AEVUM_DEVICE_PENDING);
    return true;
}

static bool start_and_check(SndEdge *origin, uint32_t *handle)
{
    SndSynthClip clip = {patch, events, 2, 2};
    uint32_t other = 0x12345678u;

    CHECK(snd_time(origin) == OK);
    *origin = after(*origin, 320000);
    CHECK(snd_synth_clip_at(&clip, 0, origin, handle) == OK);
    CHECK(snd_synth_clip_at(&clip, 0, origin, &other) == AEVUM_DEVICE_BUSY);
    CHECK(other == 0x12345678u);
    events[0].value = 65000;
    CHECK(snd_wait(origin) == OK && snd_update() == OK);
    CHECK(*AEVUM_VOICE_FREQ(0) == 12000u);
    SndEdge first = after(*origin, 328000);
    CHECK(snd_wait(&first) == OK);
    CHECK(*AEVUM_VOICE_FREQ(0) == 12000u);
    CHECK(snd_update() == OK && *AEVUM_VOICE_FREQ(0) == 36000u);
    events[0].value = 36000;
    return true;
}

static bool replace_after_prefix(bool steal)
{
    SndEdge origin;
    uint32_t handle, replacement, reserved[7];

    CHECK(start_and_check(&origin, &handle));
    if (steal) {
        for (uint32_t index = 1; index < 8; index++) {
            CHECK(snd_voice_reserve(index, &reserved[index - 1]) == OK);
        }
    } else {
        CHECK(snd_synth_clip_cancel(handle) == OK);
    }
    CHECK(snd_voice_start(&patch, 1, &replacement) == OK && (replacement & 63u) == 0);
    CHECK(snd_synth_clip_cancel(handle) == AEVUM_DEVICE_INVALID);
    SndEdge end = after(origin, 1320000);
    CHECK(snd_wait(&end) == OK && snd_update() == OK);
    CHECK(*AEVUM_VOICE_FREQ(0) == 12000 && *AEVUM_VOICE_CONTROL(0) == (SND_VOICE_PULSE | 1u));
    CHECK(snd_voice_stop(replacement) == OK);
    if (steal) {
        for (uint32_t index = 0; index < 7; index++) {
            CHECK(snd_voice_stop(reserved[index]) == OK);
        }
    }
    return true;
}

int main(void)
{
    bool ok = snd_init() == OK && reject_invalid() && replace_after_prefix(false) &&
              replace_after_prefix(true) && snd_shutdown() == OK;
    if (ok) {
        Print("snd-clip lifecycle passed\n");
    }
    return ok ? 85 : 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
