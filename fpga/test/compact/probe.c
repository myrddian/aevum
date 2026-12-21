// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cons32_compact.h>
#include <cons32_g2.h>
#include <cons32_gfx.h>
#include <cons32_gfx2.h>
#include <cons32_snd.h>
#include <kernel.h>

#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (0)
#define UNAVAILABLE CONS32_DEVICE_FAULT_UNAVAILABLE

/* Test the installed kernel's probe and LIBSND against the real bus. */
static int check_dsp(void)
{
    static uint32_t file[SND_DSP_V1_BYTES / 4];
    SndDspInfo info;
    SndDspEdit edit = {1, 4096};

    CHECK(SoundDspVersion() == 0x44535002u);
    CHECK(FileRead("/SYS/SOUND/TONE.DSP", (uint8_t *)file, sizeof(file)) == sizeof(file));
    CHECK(snd_dsp_load(file, sizeof(file)) == CONS32_DEVICE_OK);
    CHECK(snd_dsp_info(&info) == CONS32_DEVICE_OK && info.patch_id == 0x544f4e01u);
    CHECK(snd_dsp_play(info.patch_id, info.generation) == CONS32_DEVICE_OK);
    CHECK(snd_dsp_apply(&edit, 1) == CONS32_DEVICE_OK);
    CHECK(snd_dsp_info(&info) == CONS32_DEVICE_OK && !info.fault && (info.cost & 2047u) == 36);
    CHECK(snd_dsp_stop() == CONS32_DEVICE_OK);
    CHECK(snd_dsp_drop() == CONS32_DEVICE_OK);
    return 0;
}

/* Rate zero lets the test inspect both pointer sets before the next boundary. */
static int check_sound(void)
{
    uint8_t data[32] = {0};
    uint32_t handle, position;
    SndSamplePlay play = {0, 2, 11, 2, 8, 0, 127, 128, 0};

    CHECK(snd_init() == CONS32_DEVICE_OK);
    CHECK(snd_sample_begin(CONS32_COMPACT_SAMPLE_BYTES + 1u, SND_SAMPLE_S8, &handle) == CONS32_DEVICE_INVALID);
    CHECK(snd_sample_upload(data, sizeof(data), SND_SAMPLE_S16, &play.sample) == CONS32_DEVICE_OK);
    CHECK(snd_sample_play(&play, 1, &handle) == CONS32_DEVICE_OK);
    CHECK(snd_sample_position(handle, &position) == CONS32_DEVICE_OK && position == 0);
    CHECK(snd_sample_stop(handle) == CONS32_DEVICE_OK);
    CHECK(snd_music_reserve(4) == CONS32_DEVICE_OK);
    CHECK(snd_music_start(0, &play) == CONS32_DEVICE_OK);
    CHECK(*CONS32_COMPACT_START(0) == 4 && *CONS32_COMPACT_END(0) == 11);
    CHECK(*CONS32_COMPACT_CURRENT(0) == 2 && *CONS32_COMPACT_CONTROL(0) == 67);
    play.offset = 1;
    CHECK(snd_music_stage(0, &play) == CONS32_DEVICE_OK);
    CHECK(*CONS32_COMPACT_NEXT_CURRENT(0) == 1 && *CONS32_COMPACT_NEXT_END(0) == 10);
    CHECK(*CONS32_COMPACT_SWAP(0) == CONS32_COMPACT_SWAP_LOOP);
    CHECK(snd_music_release() == CONS32_DEVICE_OK);
    int dsp = check_dsp();
    if (dsp) {
        return dsp;
    }
    CHECK(snd_shutdown() == CONS32_DEVICE_OK);
    return 0;
}

/* Run as the first graphics client on the compact board. Leave the shell in text mode. */
static int check_profile(void)
{
    uint32_t rgb = 0x345678u;
    uint32_t readback = 0;
    Cons32GfxRegion region = {0};

    CHECK(__builtin_mulh(-65536, 65536) == -1);
    CHECK(__builtin_mulq16(-98304, 163840) == -245760);
    CHECK(__builtin_mulq16(-1, 1) == -1);
    CHECK((*CONS32_SYSTEM_FEATURES & 8u) != 0);
    CHECK((*CONS32_GFX2_STATUS & CONS32_GFX2_INLINE_CP) != 0);
    CHECK(*CONS32_GFX2_TRAM_INPUT_SIZE == 65536u && *CONS32_GFX2_VRAM_SIZE == 16777216u);
    CHECK(g2_open(CONS32_G2_640, CONS32_G2_TEXT_OVERLAY) == UNAVAILABLE);
    CHECK(g2_open(CONS32_G2_640, 0) == CONS32_DEVICE_OK);
    CHECK(GraphicsLend(1) < 0);
    CHECK((CONS32_GFX2_SLOT(0)[5] & 3u) == 1u);
    CHECK(g2_palette_set(CONS32_G2_PALETTE_RASTER, 231, &rgb, 1) == CONS32_DEVICE_OK);
    CHECK(g2_palette_get(CONS32_G2_PALETTE_RASTER, 231, &readback, 1) == CONS32_DEVICE_OK);
    CHECK(readback == rgb);
    CHECK(g2_palette_get(CONS32_G2_PALETTE_SCENE, 0, &readback, 1) == UNAVAILABLE);
    CHECK(g2_glyphs(NULL) == UNAVAILABLE && g2_region_set(0, NULL) == UNAVAILABLE);
    CHECK(g2_close() == CONS32_DEVICE_OK);

    CHECK(gfx_open(CONS32_GFX_DIRECT_640, CONS32_GFX_TEXT_OVERLAY) == UNAVAILABLE);
    CHECK(gfx_open(CONS32_GFX_DIRECT_640, 0) == CONS32_DEVICE_OK);
    CHECK((CONS32_GFX2_SLOT(0)[5] & 3u) == 1u);
    CHECK(gfx_region_set(0, &region) == UNAVAILABLE);
    CHECK(gfx_copper_begin(CONS32_GFX_COPPER_SCENE) == UNAVAILABLE);
    CHECK(gfx_close() == CONS32_DEVICE_OK);

    *CONS32_COMPACT_CURRENT(11) = 0x3ffffu;
    CHECK(*CONS32_COMPACT_CURRENT(11) == 0x3ffffu);
    *CONS32_COMPACT_CURRENT(11) = 0;
    *CONS32_COMPACT_PAIRS(1) = 7;
    CHECK(*CONS32_COMPACT_PAIRS(1) == 7 && *CONS32_COMPACT_PAIRS(0) == 0);
    *CONS32_COMPACT_PAIRS(1) = 0;
    return check_sound();
}

int main(void)
{
    int error = check_profile();

    if (error == 0) {
        Print("Compact checks passed\n");
    } else {
        Print("Compact failed at line %d\n", error);
    }
    return error;
}
