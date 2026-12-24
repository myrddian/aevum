/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <aevum_snd.h>
#include <kernel.h>

#define OK AEVUM_DEVICE_OK
#define SENTINEL 0x12345678u
#define START_LEAD 320000u
#define FIRST_EVENT 640000u
#define CHECK(test) do { if (!(test)) { Print("snd-sample-clip line %d\n", __LINE__); return false; } } while (0)

static const uint8_t pcm[128] = {32u, 64u, 96u, 127u, 64u, 32u, 16u, 8u};

static SndEdge after(SndEdge start, uint32_t delta)
{
    SndEdge result = {start.low + delta, start.high + (start.low + delta < start.low)};
    return result;
}

static bool wait_until(SndEdge deadline)
{
    AevumDeviceStatus status;
    do {
        status = snd_wait(&deadline);
    } while (status == AEVUM_DEVICE_PENDING);
    return status == OK;
}

static bool playing(uint32_t channel)
{
    return (*AEVUM_CHANNEL_CONTROL(channel) & AEVUM_CHANNEL_PLAY) != 0;
}

static SndSamplePlay segment(uint32_t sample, uint32_t loop_length)
{
    SndSamplePlay play = {sample, 0, sizeof pcm, 0, loop_length, 0x10000u, 100, 128, 0};
    return play;
}

static bool start(const SndEdge *origin)
{
    SndEdge deadline;
    CHECK(snd_next_deadline(&deadline) == OK);
    CHECK(deadline.low == origin->low && deadline.high == origin->high);
    CHECK(wait_until(*origin) && snd_update() == OK);
    return true;
}

static bool reject_invalid(uint32_t sample)
{
    SndSampleEvent events[] = {{FIRST_EVENT, SND_SAMPLE_CLIP_VOLUME, 200},
                               {FIRST_EVENT + 80000u, SND_SAMPLE_CLIP_STOP, 0}};
    SndSampleClip clip = {segment(sample, 0), events, 2, 2};
    SndEdge origin;
    uint32_t handle = SENTINEL;
    CHECK(snd_time(&origin) == OK);
    CHECK(snd_sample_clip_at(&clip, 0, &origin, NULL) == AEVUM_DEVICE_INVALID);
    events[0].offset = 0;
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &handle) == AEVUM_DEVICE_INVALID);
    events[0].offset = events[1].offset + 1;
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &handle) == AEVUM_DEVICE_INVALID);
    events[0].offset = FIRST_EVENT;
    events[0].value = 256;
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &handle) == AEVUM_DEVICE_INVALID);
    events[0].kind = SND_SAMPLE_CLIP_RETRIGGER;
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &handle) == AEVUM_DEVICE_INVALID);
    events[0].value = 0;
    events[0].kind = SND_SAMPLE_CLIP_STOP;
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &handle) == AEVUM_DEVICE_INVALID);
    events[0].kind = SND_SAMPLE_CLIP_RETRIGGER;
    events[1].kind = SND_SAMPLE_CLIP_VOLUME;
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &handle) == AEVUM_DEVICE_INVALID);
    events[1].kind = SND_SAMPLE_CLIP_STOP;
    clip.capacity = 1;
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &handle) == AEVUM_DEVICE_INVALID);
    CHECK(handle == SENTINEL && snd_next_deadline(&origin) == AEVUM_DEVICE_PENDING);
    return true;
}

static bool cancel_pending(void)
{
    const SndSampleEvent events[] = {{FIRST_EVENT, SND_SAMPLE_CLIP_STOP, 0}};
    SndEdge origin;
    uint32_t sample, handle;
    CHECK(snd_sample_upload(pcm, sizeof pcm, SND_SAMPLE_S8, &sample) == OK);
    SndSampleClip clip = {segment(sample, 0), events, 1, 1};
    CHECK(snd_time(&origin) == OK);
    origin = after(origin, START_LEAD);
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &handle) == OK);
    CHECK(snd_sample_free(sample) == AEVUM_DEVICE_BUSY && !playing(0));
    CHECK(snd_sample_clip_cancel(handle) == OK);
    CHECK(snd_sample_clip_cancel(handle) == AEVUM_DEVICE_INVALID);
    CHECK(snd_sample_free(sample) == OK);
    CHECK(wait_until(after(origin, FIRST_EVENT + 8000u)) && snd_update() == OK);
    CHECK(!playing(0) && snd_next_deadline(&origin) == AEVUM_DEVICE_PENDING);
    return true;
}

static bool replay_one_shot(uint32_t sample)
{
    SndSampleEvent events[] = {{FIRST_EVENT, SND_SAMPLE_CLIP_RATE, 0x15000u},
                               {FIRST_EVENT, SND_SAMPLE_CLIP_VOLUME, 20},
                               {FIRST_EVENT, SND_SAMPLE_CLIP_PAN, 40},
                               {FIRST_EVENT, SND_SAMPLE_CLIP_RETRIGGER, 0},
                               {FIRST_EVENT, SND_SAMPLE_CLIP_VOLUME, 225},
                               {FIRST_EVENT + 24000u, SND_SAMPLE_CLIP_STOP, 0}};
    SndSampleClip clip = {segment(sample, 0), events, 6, 6};
    SndEdge origin;
    uint32_t handle, other = SENTINEL;
    CHECK(snd_time(&origin) == OK);
    origin = after(origin, START_LEAD);
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &handle) == OK);
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &other) == AEVUM_DEVICE_BUSY && other == SENTINEL);
    events[0].value = 0;
    events[1].value = 255;
    events[2].value = 255;
    clip.play.rate = 0;
    CHECK(start(&origin));
    CHECK(*AEVUM_CHANNEL_RATE(0) == 0x10000u);
    CHECK(wait_until(after(origin, 180000u)));
    CHECK(!playing(0) && *AEVUM_CHANNEL_POSITION(0) == sizeof pcm - 1);
    CHECK(snd_sample_free(sample) == AEVUM_DEVICE_BUSY);
    CHECK(wait_until(after(origin, FIRST_EVENT + 2600u)));
    CHECK(!playing(0) && *AEVUM_CHANNEL_VOLUME(0) == 100u);
    CHECK(snd_update() == OK);
    CHECK(playing(0) && *AEVUM_CHANNEL_POSITION(0) < sizeof pcm);
    CHECK(*AEVUM_CHANNEL_RATE(0) == 0x15000u && *AEVUM_CHANNEL_VOLUME(0) == 225u);
    CHECK(*AEVUM_CHANNEL_PAN(0) == 40u);
    CHECK(wait_until(after(origin, FIRST_EVENT + 26000u)) && snd_update() == OK);
    CHECK(!playing(0) && *AEVUM_CHANNEL_POSITION(0) < sizeof pcm);
    CHECK(snd_sample_clip_cancel(handle) == AEVUM_DEVICE_INVALID);
    CHECK(snd_next_deadline(&origin) == AEVUM_DEVICE_PENDING);
    return true;
}

static bool steal_after_prefix(uint32_t sample)
{
    const SndSampleEvent events[] = {{FIRST_EVENT, SND_SAMPLE_CLIP_RATE, 0x17000u},
                                    {FIRST_EVENT + 400000u, SND_SAMPLE_CLIP_PAN, 214},
                                    {FIRST_EVENT + 800000u, SND_SAMPLE_CLIP_STOP, 0}};
    SndSampleClip clip = {segment(sample, sizeof pcm), events, 3, 3};
    SndSamplePlay replacement = segment(sample, sizeof pcm);
    SndEdge origin;
    uint32_t handle, others[3], taken = SENTINEL;
    CHECK(snd_music_reserve(4) == OK && snd_time(&origin) == OK);
    origin = after(origin, START_LEAD);
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &handle) == OK && start(&origin));
    CHECK(playing(4));
    for (uint32_t i = 0; i < 3; i++) {
        CHECK(snd_sample_play(&replacement, 2, &others[i]) == OK && (others[i] & 63u) == 5u + i);
    }
    CHECK(wait_until(after(origin, FIRST_EVENT + 18000u)) && snd_update() == OK);
    CHECK(*AEVUM_CHANNEL_RATE(4) == 0x17000u);
    CHECK(snd_sample_play(&replacement, 0, &taken) == AEVUM_DEVICE_BUSY && taken == SENTINEL);
    CHECK(snd_sample_play(&replacement, 1, &taken) == OK && (taken & 63u) == 4u);
    CHECK(snd_sample_clip_cancel(handle) == AEVUM_DEVICE_INVALID);
    CHECK(wait_until(after(origin, FIRST_EVENT + 940000u)) && snd_update() == OK);
    CHECK(playing(4) && *AEVUM_CHANNEL_RATE(4) == 0x10000u && *AEVUM_CHANNEL_PAN(4) == 128u);
    CHECK(snd_sample_stop(taken) == OK);
    for (uint32_t i = 0; i < 3; i++) {
        CHECK(snd_sample_stop(others[i]) == OK);
    }
    CHECK(snd_music_release() == OK);
    return true;
}

static bool shutdown_playing(uint32_t sample)
{
    const SndSampleEvent events[] = {{FIRST_EVENT, SND_SAMPLE_CLIP_PAN, 230},
                                    {FIRST_EVENT + 500000u, SND_SAMPLE_CLIP_STOP, 0}};
    SndSampleClip clip = {segment(sample, sizeof pcm), events, 2, 2};
    SndEdge origin;
    uint32_t handle;
    CHECK(snd_time(&origin) == OK);
    origin = after(origin, START_LEAD);
    CHECK(snd_sample_clip_at(&clip, 0, &origin, &handle) == OK && start(&origin));
    CHECK(playing(0) && snd_shutdown() == OK && !playing(0));
    CHECK(snd_init() == OK && wait_until(after(origin, FIRST_EVENT + 520000u)));
    CHECK(!playing(0) && *AEVUM_CHANNEL_PAN(0) == 128u);
    CHECK(snd_next_deadline(&origin) == AEVUM_DEVICE_PENDING);
    CHECK(snd_sample_clip_cancel(handle) == AEVUM_DEVICE_INVALID);
    CHECK(snd_sample_free(sample) == AEVUM_DEVICE_INVALID);
    return true;
}

int main(void)
{
    uint32_t sample;
    bool ok = snd_init() == OK && snd_sample_upload(pcm, sizeof pcm, SND_SAMPLE_S8, &sample) == OK &&
              reject_invalid(sample) && cancel_pending() && replay_one_shot(sample) &&
              steal_after_prefix(sample) &&
              shutdown_playing(sample) && snd_shutdown() == OK;
    if (ok) {
        Print("snd-sample-clip lifecycle passed\n");
    }
    return ok ? 85 : 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
