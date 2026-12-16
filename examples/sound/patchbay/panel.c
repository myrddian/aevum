// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "bay.h"
#include <cons32_draw.h>

uint8_t sine[512];
static struct {
    uint8_t table[512];
    uint32_t palette[256];
    uint8_t pixels[640*688];
} art;
static CoreView back, sheet;
static CoreFrame frame;

Cons32DeviceStatus panel_open(void)
{
    CoreResource asset;
    CoreSurface surface = {0, 640, 688, 640, 8, CORE_VRAM, 0, 0};
    if (FileRead("/DEMO/BAY.DAT", (uint8_t *)&art, sizeof(art)) != sizeof(art)) {
        return CONS32_DEVICE_INVALID;
    }
    memcpy(sine, art.table, sizeof(sine));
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

static Cons32DeviceStatus matrix(void)
{
    for (int j = 0; j < PORTS; j++) {
        int s = patch.port[j];
        if (s != NO_SRC) {
            TRY(copy(122+30*s, 150+23*j, 100+30*s, 516, 24, 18));
        }
    }
    if (ui.mode == MATRIX) {
        int x = 120+30*ui.col, y = 148+23*ui.row;
        TRY(fill(x, y, 28, 2, 7));
        TRY(fill(x, y+20, 28, 2, 7));
        TRY(fill(x, y, 2, 22, 7));
        TRY(fill(x+26, y, 2, 22, 7));
        TRY(fill(22, y+4, 3, 14, 8));
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus controls(void)
{
    for (int i = 0; i < POINTS; i++) {
        int x = 398+13*i;
        int y = 168-patch.point[i]*2;
        int ny = 168-patch.point[(i+1)%POINTS]*2;
        TRY(draw_line(&frame, back, x, y, x+13, ny, 10, 0));
        bool focus = ui.mode == WAVEFORM && i == ui.point;
        int r = focus ? 3 : 1;
        TRY(fill(x-r, y-r, 2*r+1, 2*r+1, focus ? 7 : 10));
    }
    for (int i = 0; i < KNOBS; i++) {
        if (patch.knob[i]) {
            TRY(copy(486, 260+i*15, 352, 516, 8*patch.knob[i], 8));
        }
    }
    if (ui.mode == DIALS) {
        TRY(fill(390, 259+15*ui.knob, 6, 10, 9));
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus status(void)
{
    int x = 16+154*patch.preset;
    TRY(copy(x, 58, x, 480, 146, 28));
    TRY(copy(16, 397, 160*(ui.status%3), 545+24*(ui.status/3), 148, 22));
    TRY(copy(223, 400, ui.playing ? 0 : 82, 598, 56, 16));
    TRY(copy(321, 400, ui.rhythm ? 164 : 246, 598, 64, 16));
    TRY(copy(16, 427, 0, 620+20*ui.mode, 242, 16));
    int n = ui.status == EDIT ? 1280-ui.cost : ui.spare;
    if (n > 0) {
        TRY(fill(406, 34, 1+n/6, 6, ui.status == EDIT ? 9 : 8));
    }
    for (int col = 0; col < 4; col++) {
        TRY(copy(527-8*col, 12, 8*(n%10), 516, 8, 16));
        n /= 10;
    }
    for (int i = 0; i < 16; i++) {
        int color = i%4 ? 3 : 4;
        if (ui.step >= 0 && (ui.step&15) == i) {
            color = 8;
        }
        TRY(fill(401+14*i, 403, 10, 10, color));
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus present(void)
{
    CoreFence fence;
    TRY(core_begin(ctx, &frame));
    TRY(copy(0, 0, 0, 0, 640, 480));
    TRY(matrix());
    TRY(controls());
    TRY(status());
    if (ui.mouse) {
        int x = ui.x, y = ui.y;
        TRY(fill(x-4, y-1, 11, 3, 0));
        TRY(fill(x, y-5, 3, 11, 0));
        TRY(fill(x-4, y, 11, 1, 7));
        TRY(fill(x+1, y-5, 1, 11, 7));
    }
    TRY(core_submit(&frame, &fence));
    return core_wait(ctx, fence, CORE_PUBLISHED, 3000);
}
