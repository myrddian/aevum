/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <aevum_copper_blitter.h>
#include <aevum_gfx.h>
#include <aevum_snd.h>
#include <kernel.h>
#include <stddef.h>

#define OK AEVUM_DEVICE_OK
#define CHECK(condition) do { \
    if (!(condition)) { \
        Print("profile device check line %d\n", __LINE__); \
        return false; \
    } \
} while (0)

static uint8_t bytes[260];
static uint32_t bitmap;

static void peer(void)
{
    TaskExit(__builtin_rdctx(11) == 0 && __builtin_rdctx(14) == 0 ? 17 : 1);
}

/* A refused access leaves interrupts off and the task's refusal registers to this task. */
static bool sealed_access(void)
{
    uint32_t value;

    __builtin_wrctx(11, 0xffffffffu);
    __builtin_wrctx(12, 0xf0051000u);
    __builtin_wrctx(13, 3);
    __builtin_di();
    uint32_t refused = __builtin_mmio_read32(AEVUM_IRQ_ACK, &value);
    uint32_t interrupt_state = __builtin_rdctx(7);
    __builtin_ei();
    CHECK(refused == 1 && interrupt_state == 0);
    int32_t sibling = TaskSpawnFn(peer, "profile-peer", TASK_INTERACTIVE, 1);
    CHECK(sibling > 0 && TaskWait(sibling) == 17);
    CHECK(__builtin_rdctx(11) == 0xffffffffu && __builtin_rdctx(12) == 0xf0051000u &&
          __builtin_rdctx(13) == 3);
    return true;
}

static bool graphics(void)
{
    uint32_t rgb;
    uint32_t frame;
    uint32_t flip;
    bytes[1] = 17;
    bytes[32] = 29;
    CHECK(gfx_open(AEVUM_GFX_DEFAULT, 0) == OK && *AEVUM_VIDEO_RASTER == 1);
    CHECK(gfx_palette_set(17, 0x112233u) == OK && gfx_palette_get(17, &rgb) == OK &&
          rgb == 0x112233u);
    CHECK(gfx_bitmap_alloc(32, 1, &bitmap) == OK);
    CHECK(gfx_bitmap_upload(bitmap, bytes + 1, 32, 32) == OK);
    CHECK(gfx_fill(15, 21, 76, 49, 17) == OK && gfx_present(&flip) == OK);
    frame = *AEVUM_VIDEO_FRAME;
    uint32_t observed;
    CHECK(gfx_wait_frame(&observed) == OK && observed != frame);
    /* The physical refusal registers are supervisor context. */
    if (!DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PROBE, 0, 0, 0)) {
        CHECK(sealed_access());
    }
    CHECK(gfx_close() == OK);
    return true;
}

static bool sound(void)
{
    SndEdge start;
    SndEdge end;
    uint32_t sample;
    uint32_t lane;

    CHECK(snd_init() == OK && snd_time(&start) == OK);
    SndEdge deadline = start;
    deadline.low += 50000u;
    deadline.high += deadline.low < start.low;
    CHECK(snd_wait(&deadline) == OK && snd_time(&end) == OK && end.low - start.low >= 50000u);
    for (uint32_t i = 0; i < 259; i++) {
        bytes[i + 1] = (uint8_t)(7u * i + 3u);
    }
    CHECK(snd_sample_upload(bytes + 1, 259, SND_SAMPLE_S8, &sample) == OK);
    *AEVUM_SOUND_SRAM_ADDR = 0;
    CHECK(*AEVUM_SOUND_SRAM_DATA == 0x18110a03u);
    *AEVUM_SOUND_SRAM_ADDR = 256;
    CHECK(*AEVUM_SOUND_SRAM_DATA == 0x00110a03u);
    SndSamplePlay play = {sample, 0, 259, 0, 0, 65536, 200, 128, SND_SAMPLE_IRQ};
    *AEVUM_SOUND_STATUS = 255u;
    CHECK(snd_time(&start) == OK && snd_sample_play(&play, 0, &lane) == OK);
    CHECK(snd_sample_wait(lane) == OK && snd_time(&end) == OK);
    CHECK(end.low - start.low > 90000u && snd_sample_free(sample) == OK);
    CHECK(snd_shutdown() == OK);
    return true;
}

int main(void)
{
    if (!graphics() || !sound()) {
        return 9;
    }
    Print("profile devices and precise waits passed\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
