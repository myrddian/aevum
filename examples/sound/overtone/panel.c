// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "overtone.h"
#include <cons32_draw.h>

static struct {
    uint32_t palette[256];
    uint8_t pixels[640 * 720];
} art;
static CoreView back, sheet;
static CoreFrame frame;

Cons32DeviceStatus panel_init(void)
{
    CoreResource asset;
    CoreSurface surface = {0, 640, 720, 640, 8, CORE_VRAM, 0, 0};
    if (FileRead("/DEMO/PANEL.DAT", (uint8_t *)&art, sizeof(art)) != sizeof(art)) {
        return CONS32_DEVICE_INVALID;
    }
    TRY(core_backbuffer(ctx, CORE_RASTER_BACK, &back));
    TRY(core_alloc(ctx, CORE_VRAM, sizeof(art.pixels), 0, &asset));
    TRY(core_upload(ctx, asset, 0, art.pixels, sizeof(art.pixels), NULL));
    TRY(core_view(ctx, asset, &surface, &sheet));
    return core_palette(ctx, 0, 0, art.palette, 256);
}

static Cons32DeviceStatus copy(int x, int y, int sx, int sy, int w, int h)
{
    CoreRect rect = {sx, sy, w, h};
    return draw_copy(&frame, back, x, y, sheet, rect, 0);
}

static Cons32DeviceStatus fill(int x, int y, int w, int h, int c)
{
    CoreRect rect = {x, y, w, h};
    return draw_fill(&frame, back, rect, c, 0);
}

static Cons32DeviceStatus score(void)
{
    int bar = synth.step < 0 ? 0 : synth.step / 16;
    int pos = synth.step & 15;
    TRY(copy(209, 117, 80*bar, 518, 64, 16));
    TRY(copy(413, 117, synth.auto_play ? 456 : 520, 518, 56, 16));
    TRY(copy(540, 117, synth.running ? 328 : 392, 518, 56, 16));
    if (synth.running) {
        TRY(copy(83+33*pos, 143, 0, 541, 30, 35));
    }
    for (int i = 0; i < 16; i++) {
        int x = 83 + 33*i;
        bool active = synth.running && pos == i;
        int midi = melody[bar][i];
        if (midi) {
            TRY(fill(x+2, 171-(midi-66)*17/10, 26, 5, active ? 6 : 7));
        }
        if (bass[i]) {
            TRY(fill(x+2, 205-bass[i]/2, 26, 4, active ? 6 : 9));
        }
    }
    TRY(fill(83, 184, 458, 5, 8));
    if (synth.running) {
        TRY(fill(83+33*pos, 182, 30, 9, pos < 14 ? 6 : 3));
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus keyboard(void)
{
    static const int offset[12] = {0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 11, 12};
    for (int v = 4; v < 8; v++) {
        int note = synth.note[v];
        if (note) {
            int dx = note == 72 ? 14 : offset[note % 12];
            int x = 56 + dx*75/2;
            int y = dx & 1 ? 400 : 430;
            TRY(fill(x-16, y, 32, 5, dx & 1 ? 7 : 10));
        }
    }
    return CONS32_DEVICE_OK;
}

/* The contour is schematic. The sliders use a quadratic time scale. */
static Cons32DeviceStatus contour(void)
{
    int peak = 121 + 2*synth.level[ATTACK];
    int hold = peak + 6 + 2*synth.level[DECAY];
    int y = 249 - synth.level[SUSTAIN];
    int end = 220 + 3*synth.level[RELEASE];
    TRY(draw_line(&frame, back, 116, 249, peak, 232, 8, 0));
    TRY(draw_line(&frame, back, peak, 232, hold, y, 8, 0));
    TRY(draw_line(&frame, back, hold, y, 214, y, 8, 0));
    return draw_line(&frame, back, 214, y, end, 249, 8, 0);
}

Cons32DeviceStatus present(void)
{
    CoreFence fence;
    TRY(core_begin(ctx, &frame));
    TRY(copy(0, 0, 0, 0, 640, 480));
    int tab = 20 + synth.preset * 101;
    TRY(copy(tab, 65, tab, 480, 95, 30));
    TRY(score());
    TRY(contour());
    int knob = 20 + synth.knob * 76;
    TRY(copy(knob, 258, knob, 580, 68, 62));
    for (int i = 0; i < KNOBS; i++) {
        int x = 30 + 76*i;
        if (synth.level[i]) {
            TRY(copy(x, 289, x, 648, 3*synth.level[i], 17));
        }
    }
    for (int i = 0; i < 4; i++) {
        if (synth.bypass & (1 << i)) {
            int x = 20 + 152*i;
            TRY(copy(x, 332, x, 676, 144, 26));
        }
    }
    TRY(keyboard());
    TRY(core_submit(&frame, &fence));
    return core_wait(ctx, fence, CORE_PUBLISHED, 3000);
}
