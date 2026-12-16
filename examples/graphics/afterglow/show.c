/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "glow.h"

#include <cons32.h>
#include <cons32_compact.h>
#include <cons32_snd.h>
#include <kernel.h>
#include <stdbool.h>
#include <string.h>

#define RATE 11025u
#define BAR (2u * RATE)
#define FINISH (90u * BAR)

Atlas atlas;
CoreContext ctx;
CoreView view[FIELDS];
CoreFrame frame;
static CoreView screen;
#define SCORE_BYTES (181u * RATE)
static uint32_t score[(SCORE_BYTES + 3u) / 4u];
static bool compact;
static uint32_t moves[1440];

int32_t wave(uint32_t angle)
{
    return atlas.sine[angle & 1023u];
}

static Cons32DeviceStatus prepare(void)
{
    CoreResource input;
    uint32_t done;
    TRY(core_backbuffer(ctx, CORE_RASTER_BACK, &screen));
    TRY(core_alloc(ctx, CORE_VRAM, sizeof(atlas.pixels), 0, &input));
    TRY(core_upload(ctx, input, 0, atlas.pixels, sizeof(atlas.pixels), &done));
    if (done != sizeof(atlas.pixels)) {
        return CONS32_DEVICE_IO;
    }
    for (uint32_t i = 0; i < FIELDS; i++) {
        Field f = atlas.view[i];
        uint32_t flags = CORE_MANAGED | (i == FACET ? 0 : CORE_WRAP);
        CoreSurface s = {f.offset, f.width, f.height, f.width, 8, CORE_INPUT, flags, 0};
        TRY(core_view(ctx, input, &s, &view[i]));
    }
    TRY(effects());
    TRY(core_palette(ctx, 0, 0, atlas.palette, 256));
    for (uint32_t y = 0; y < 360; y++) {
        moves[4 * y] = CONS32_COPPER_MOVE(60 + y, CONS32_COPPER_RASTER_RGB(1));
        moves[4 * y + 1] = atlas.sky[y];
        moves[4 * y + 2] = CONS32_COPPER_MOVE(60 + y, CONS32_COPPER_RASTER_RGB(2));
        moves[4 * y + 3] = atlas.sun[y];
    }
    return core_copper_commit(ctx, moves, 720);
}

static Cons32DeviceStatus render(uint32_t section, uint32_t t, uint32_t remaining, CoreFence *fence)
{
    TRY(core_begin(ctx, &frame));
    TRY(core_begin_bands(&frame, screen, 0));
    TRY(scene(section, t, remaining));
    TRY(core_end_bands(&frame));
    return core_submit(&frame, fence);
}

static Cons32DeviceStatus start(uint32_t sample, uint32_t offset, uint32_t *channel)
{
    if (compact) {
        return stream_start(score, SCORE_BYTES, offset);
    }
    SndSamplePlay play = {sample, offset, SCORE_BYTES - offset, 0, 0, 0, 255, 128, 0};
    TRY(snd_sample_rate_hz(RATE, &play.rate));
    return snd_sample_play(&play, 1, channel);
}

/* The music clock advances even when a draw spans more than one refresh.
 * Map it to 60 ticks per second. A cue never depends on the previous picture. */
static Cons32DeviceStatus play(uint32_t sample, bool report)
{
    static const uint32_t cuts[] = {0, 8, 18, 28, 38, 48, 60, 72, 82, 90};
    uint32_t channel = 0, section = 0, offset = 0, count = 0;
    CoreFence fence = 0;
    TRY(start(sample, 0, &channel));
    for (;;) {
        if (KeyAvail()) {
            int32_t key = GetChar();
            if (key == 'q' || key == 'Q' || key == 3) {
                break;
            }
            if (key == 'r' || key == 'R' || (key >= '1' && key <= '9')) {
                section = key >= '1' && key <= '9' ? key - '1' : 0;
                offset = cuts[section] * BAR;
                if (!compact) {
                    TRY(snd_sample_stop(channel));
                }
                TRY(start(sample, offset, &channel));
            }
        }
        uint32_t position;
        if (compact) {
            TRY(stream_position(&position));
        } else {
            TRY(snd_sample_position(channel, &position));
            position += offset;
        }
        if (position >= FINISH) {
            break;
        }
        while (position >= cuts[section + 1] * BAR) {
            section++;
        }
        uint32_t t = (position - cuts[section] * BAR) * 60 / RATE;
        uint32_t duration = (cuts[section + 1] - cuts[section]) * 120;
        TRY(render(section, t, duration - t, &fence));
        TRY(core_wait(ctx, fence, CORE_STARTED, 2000));
        count++;
    }
    if (fence) {
        TRY(core_wait(ctx, fence, CORE_PUBLISHED, 2000));
    }
    if (report) {
        Print("AFTERGLOW section %u frames %u\n", section + 1, count);
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus run(bool report)
{
    uint32_t sample = 0;
    TRY(snd_set_master(255, 255));
    compact = (*CONS32_IRQ_ENABLE & (1u << 8)) && CONS32_COMPACT_PROFILE(*CONS32_SYSTEM_FEATURES);
    if (!compact) {
        TRY(snd_sample_upload((const uint8_t *)score, SCORE_BYTES, SND_SAMPLE_S8, &sample));
    }
    TRY(prepare());
    return play(sample, report);
}

int main(int argc, char **argv)
{
    if (FileRead("/DEMO/GLOW.DAT", (uint8_t *)&atlas, sizeof(atlas)) != sizeof(atlas) ||
        FileRead("/DEMO/GLOW.PCM", (uint8_t *)score, SCORE_BYTES) != SCORE_BYTES) {
        Print("AFTERGLOW needs GLOW.DAT and GLOW.PCM\n");
        return 1;
    }
    Cons32DeviceStatus status = snd_init();
    if (status == CONS32_DEVICE_OK) {
        status = core_open(CORE_640, 0, &ctx);
        if (status == CONS32_DEVICE_OK) {
            status = run(argc > 1 && !strcmp(argv[1], "bench"));
            Cons32DeviceStatus closed = core_close(ctx);
            if (status == CONS32_DEVICE_OK) {
                status = closed;
            }
        }
        Cons32DeviceStatus audio = snd_shutdown();
        if (status == CONS32_DEVICE_OK) {
            status = audio;
        }
    }
    if (status) {
        Print("AFTERGLOW failed %d\n", status);
        return 1;
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
