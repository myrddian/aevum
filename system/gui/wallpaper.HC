/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// A four-pixel sunset over the lake. Generate a strip at a time on the
// guest and retain the finished indexed image in VRAM across window moves.
#define SKY_ROWS (DESK_BOTTOM - GUI_CELL_H) // 704, or 736 on the V2 display, above its taskbar
#define SKY_FIRST 32
static U32 sky_colours[] = {
    0x11132f, 0x17193d, 0x211d50, 0x302461, 0x422969, 0x5c3075, 0x793879, 0x98417c,
    0xbc4e79, 0xe56378, 0xfb8275, 0xffa072, 0xffbf7c, 0xffd686, 0xffe8aa, 0xfff3ce,
    0x161c43, 0x232556, 0x392f69, 0x573775, 0x733c78, 0x9d5179, 0xd96578, 0xffab78,
    0x12152e, 0x1d1940, 0x302051, 0x54275f, 0x783065, 0xad456a, 0xffecbf, 0xffffff
};
static U32 sky_lines[4][256];
static I32 far_ridge[256], near_ridge[256];
static CoreResource sky;
static CoreBinding read_sky;
static CoreView sky_input;
static CoreView landscape;
static U32 sky_seed;

static U32 SkyRandom()
{
    sky_seed = sky_seed * 1664525u + 1013904223u;
    return sky_seed >> 16;
}

static U0 SkyRidge(I32 *height, I32 *points)
{
    for (I32 x = 0; x < 256; x++) {
        I32 k = x >> 4;
        I32 h = points[k] * (16 - (x & 15)) + points[k + 1] * (x & 15);
        height[x] = (h >> 4) + (SkyRandom() & 3);
    }
}

static U0 SkyLine(I32 y)
{
    I32 water = y - 108;
    I32 dy = y - 79;
    I32 colour = water < 0 ? y / 9 : 20 - (water >> 4);
    if (colour < 16 && water >= 0) {
        colour = 16; // the deepest water, under row 44 on the V2 display
    }
    U32 *line = sky_lines[0];
    __builtin_fillw(line, (SKY_FIRST + colour) * 0x01010101u, 256);
    if (y < 68) {
        line[SkyRandom() & 255] = (SKY_FIRST + 15) * 0x01010101u;
    }
    if (water >= 0) {
        for (I32 i = 0; i < 7; i++) {
            I32 x = SkyRandom() & 255;
            I32 w = 1 + (SkyRandom() & 15);
            I32 shade = colour + (SkyRandom() & 1);
            __builtin_fillw(line + x, (SKY_FIRST + shade) * 0x01010101u, w > 256 - x ? 256 - x : w);
        }
        I32 start = 178 + (SkyRandom() & 31);
        __builtin_fillw(line + start, (SKY_FIRST + 23 - (water >> 4)) * 0x01010101u, 5 + (SkyRandom() & 15));
    }
    for (I32 x = 0; x < 256; x++) {
        I32 dx = x - 202;
        I32 c = -1;
        if (dx * dx + dy * dy < 900 && (dy < 0 || (y & 3))) {
            c = dy < 0 ? 15 : 13;
        }
        if (water < 0 && y >= far_ridge[x]) {
            c = 28;
        }
        if (y >= near_ridge[x] && water < 8) {
            c = 26;
        }
        if (y > 111 + (x >> 1) || y > 120 + ((255 - x) >> 1)) {
            c = 24;
        }
        if (c >= 0) {
            line[x] = (SKY_FIRST + c) * 0x01010101u;
        }
    }
}

static U0 SkyPrepare()
{
    CoreSurface s = {0, GUI_WIDTH, SKY_ROWS, GUI_WIDTH, 8, CORE_VRAM, 0, 0};
    I32 far[17] = {83, 66, 72, 58, 76, 87, 80, 72, 91, 77, 94, 99, 108, 104, 90, 77, 84};
    I32 near[17] = {74, 87, 94, 90, 93, 103, 91, 97, 100, 105, 110, 117, 128, 123, 108, 100, 91};
    ScreenColours(SKY_FIRST, sky_colours, 32);
    if (failure || (landscape && !core_view_info(display, landscape, &s))) {
        return;
    }
    sky_seed = 1986;
    SkyRidge(far_ridge, far);
    SkyRidge(near_ridge, near);
    if (!sky) {
        failure = core_alloc(display, CORE_VRAM, GUI_WIDTH * SKY_ROWS, 0, &sky);
    }
    for (I32 y = 0; !failure && y < SKY_ROWS / 4; y++) {
        SkyLine(y);
        for (I32 i = 1; i < 4; i++) {
            __builtin_movew(sky_lines[i], sky_lines[0], 256);
        }
        failure = core_upload(display, sky, y * 4096, (U8 *)sky_lines, 4096, NULL);
    }
    if (!failure) {
        failure = core_view(display, sky, &s, &landscape);
    }
    if (!failure && CompactDisplay()) {
        failure = SourcePP(sky, SKY_ROWS, &sky_input, &read_sky);
    }
}

// Leave room in the draft for the overlay and both text bands even if
// many overlapping windows have fragmented the exposed wallpaper.
static U0 SkyCopy(CoreRect src)
{
    if (CompactDisplay() && src.w * src.h >= 16384 && part_count < 4) {
        CoreRect dst = {src.x, src.y + GUI_CELL_H, src.w, src.h};
        CopyRegion(back, dst, read_sky, src.x, src.y);
    } else {
        failure = draw_copy(&draft, back, src.x, src.y + GUI_CELL_H, landscape, src, 0);
    }
}

static U0 DeskBackground(class Theme *t)
{
    CoreRect src = {0, 0, GUI_WIDTH, SKY_ROWS};
    if (!strcmp(t->name, "FRIENDLY") && ScreenDraft()) {
        SkyCopy(src);
    } else {
        ScreenFill(0, GUI_CELL_H, GUI_WIDTH, SKY_ROWS, t->desktop);
    }
    for (I32 i = 0; i < ObjectVisible(); i++) {
        I32 top = 48 + i * 80;
        if (Workstation(t)) {
            ArtObject(objects[object_start + i].icon, top);
            continue;
        }
        ScreenFill(44, top + 4, 40, 40, t->icon_back);
        U32 stroke = SameColour(t, t->icon, t->body) ? t->title_text : t->icon;
        ScreenFill(40, top, 40, 40, stroke);
        ScreenFill(42, top + 2, 36, 36, t->body);
        IconQueue(IconFind(t, objects[object_start + i].icon), 52, top + 12, t->icon, t->body);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
