/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "runtime.h"
#include "cart.h"
#include "world.h"
#include <cons32_draw.h>
#include <cons32_scene2.h>
#include <cons32_text.h>
#include <string.h>

/* Expand 8x8 art to a 32x32 cell on the managed raster page. */
static CoreContext ctx;
static CoreView back;
static CoreList list;
static CoreResource map;
static SceneId scene;
static TextRun label;
static uint32_t visible, drawn;
static Cons32SceneSprite previous[32];
static bool failed;
static World world;
static uint16_t cells[64][128];
static uint32_t atlas[4096 * 8];
static uint32_t bases[BANKS], frames[BANKS], changed[BANKS];
static uint32_t held, edges, clock_ms, effect, heard;
static int frame_count;
static bool audio, music;
static int first_row = MAP_H, end_row;
static ScorePlayer player;
static char message[39], shown[39];

int ticks(void)
{
    return frame_count;
}

int btn(int key)
{
    return key >= LEFT && key <= FIRE && (held & (1u << key));
}

int tap(int key)
{
    return key >= LEFT && key <= FIRE && (edges & (1u << key));
}

int tile(int x, int y)
{
    return x >= 0 && x < MAP_W && y >= 0 && y < MAP_H ? world.map[y][x] : 1;
}

int count(int id)
{
    int n = 0;
    for (int y = 0; y < MAP_H; y++) {
        for (int x = 0; x < MAP_W; x++) {
            n += world.map[y][x] == id;
        }
    }
    return n;
}

void put(int x, int y, int id)
{
    if (x < 0 || y < 0 || x >= MAP_W || y >= MAP_H || id < 0 || id >= TILES) {
        return;
    }
    world.map[y][x] = id;
    for (int i = 0; i < 16; i++) {
        cells[4 * y + i / 4][4 * x + i % 4] = id * 16 + i;
    }
    if (first_row > y) {
        first_row = y;
    }
    if (end_row <= y) {
        end_row = y + 1;
    }
}

void spr(int slot, int art, int x, int y, int frame)
{
    if (slot < 0 || slot >= 32 || art < 0 || art >= BANKS || x < -32 || x >= 160 || y < -32 ||
        y >= 120) {
        return;
    }
    const Art *a = &world.art[art];
    if (frame == -1) {
        frame = frames[art];
    }
    if (frame < 0 || (uint32_t)frame >= a->frames) {
        return;
    }
    uint32_t side = a->side / 2;
    Cons32SceneSprite sprite = {4 * x, 4 * y, bases[art] + frame * side * side, side, side, 0, 0};
    Cons32SceneSprite *old = &previous[slot];
    uint32_t bit = 1u << slot;
    bool live = ((visible | drawn) & bit) != 0;
    drawn |= bit;
    if (!live || old->tile != sprite.tile) {
        failed |= scene_set_sprite(scene, slot, &sprite) != 0;
    } else if (old->x != sprite.x || old->y != sprite.y) {
        failed |= scene_set_position(scene, slot, sprite.x, sprite.y) != 0;
    }
    *old = sprite;
}

void tone(int midi)
{
    SndVoiceSpec spec = {0, 2048, SND_VOICE_TRIANGLE, 0x14, 0x84, 96, 128, 0};
    if (audio && !snd_voice_freq_note(midi, &spec.frequency)) {
        snd_voice_gate(effect, 0);
        snd_voice_configure(effect, &spec);
        snd_voice_gate(effect, 1);
        heard = clock_ms;
    }
}

void banner(const char *text)
{
    uint32_t i = 0;
    while (text && text[i] && i < sizeof message - 1) {
        message[i] = text[i];
        i++;
    }
    message[i] = 0;
}

static bool overlay(CoreFence *fence)
{
    uint32_t n = strlen(message);
    if (!n) {
        return !core_submit_list(ctx, list, fence);
    }
    if (strcmp(shown, message)) {
        if (text_set(label, (const uint8_t *)message, n)) {
            return false;
        }
        strcpy(shown, message);
    }
    CoreFrame frame;
    int x = 320 - n * 4;
    CoreRect panel = {x - 8, 224, n * 8 + 16, 32};
    CoreInk ink = {10, 1, 0, 0};
    return !core_begin_list(ctx, list, &frame) && !draw_fill(&frame, back, panel, 1, 0) &&
           !text_draw(&frame, back, label, x, 232, ink) && !core_submit(&frame, fence);
}

static void pack(uint32_t base, const uint8_t *src, int side)
{
    uint8_t *out = (uint8_t *)&atlas[base * 8];
    for (int y = 0; y < side; y += 2) {
        for (int x = 0; x < side; x += 2) {
            for (int v = 0; v < 8; v++) {
                for (int u = 0; u < 4; u++) {
                    *out++ = src[(y + v / 4) * side + x + u / 2] * 17;
                }
            }
        }
    }
}

static uint32_t prepare(void)
{
    for (int i = 0; i < TILES; i++) {
        pack(i * 16, world.tiles[i], 8);
    }
    uint32_t next = TILES * 16;
    for (int b = 0; b < BANKS; b++) {
        const Art *a = &world.art[b];
        bases[b] = next;
        for (uint32_t f = 0; f < a->frames; f++) {
            pack(next, a->pixels[f], a->side);
            next += a->side * a->side / 4;
        }
    }
    for (int y = 0; y < MAP_H; y++) {
        for (int x = 0; x < MAP_W; x++) {
            put(x, y, tile(x, y));
        }
    }
    return next;
}

static bool setup(void)
{
    static const uint32_t colours[] = {0x000000, 0x1d2b53, 0x7e2553, 0x008751, 0xab5236, 0x5f574f,
                                       0xc2c3c7, 0xfff1e8, 0xff004d, 0xffa300, 0xffec27, 0x00e436,
                                       0x29adff, 0x83769c, 0xff77a8, 0xffccaa};
    uint32_t n = prepare();
    CoreResource tiles;
    CoreSurface packed = {0, 64, n, 32, 4, CORE_INPUT, CORE_MANAGED, 0};
    CoreSurface grid = {0, 256, 64, 256, 8, CORE_MAP, CORE_MANAGED, 0};
    SceneConfig cfg = {0, n, 1, 32, 1, {{0, 128, 64, 0, CONS32_SCENE_OPAQUE}}};
    CoreFrame frame;
    TextFont font;
    return !core_backbuffer(ctx, CORE_RASTER_BACK, &back) &&
           !core_palette(ctx, 0, 0, colours, 16) &&
           !core_alloc(ctx, CORE_VRAM, n * 32, 0, &tiles) &&
           !core_upload(ctx, tiles, 0, (const uint8_t *)atlas, n * 32, NULL) &&
           !core_view(ctx, tiles, &packed, &cfg.tiles) &&
           !core_alloc(ctx, CORE_VRAM, sizeof cells, 0, &map) &&
           !core_view(ctx, map, &grid, &cfg.layers[0].cells) && !scene_attach(ctx, &cfg, &scene) &&
           !text_open(ctx, NULL, 1, &font) && !text_reserve(font, sizeof message - 1, &label) &&
           !core_begin(ctx, &frame) && !scene_render(&frame, back, scene) &&
           !core_compile(&frame, &list) && !core_discard(&frame);
}

static bool input(void)
{
    static const int codes[] = {80, 79, 82, 81, 44, 4, 7, 26, 22};
    edges = 0;
    while (EventAvail()) {
        uint32_t e = GetEvent();
        int key = e & 65535;
        if (((e >> 24) == 7 && (key == 'q' || key == 'Q')) || (e == 0x01010029u)) {
            return false;
        }
        if ((e >> 24) != 1) {
            continue;
        }
        for (int i = 0; i < 9; i++) {
            if (key == codes[i]) {
                uint32_t bit = 1u << (i % 5);
                if (e & 65536) {
                    edges |= bit & ~held;
                    held |= bit;
                } else {
                    held &= ~bit;
                }
            }
        }
    }
    return true;
}

static void advance(void)
{
    clock_ms = TimeMs();
    if (music) {
        score_tick(&player, &world.song);
    }
    if (audio && clock_ms - heard >= 140) {
        snd_voice_gate(effect, 0);
    }
    for (int i = 0; i < BANKS; i++) {
        const Art *a = &world.art[i];
        if (a->frames && clock_ms - changed[i] >= a->duration[frames[i]] * 50u) {
            changed[i] = clock_ms;
            frames[i] = (frames[i] + 1) % a->frames;
        }
    }
}

static bool run(bool (*step)(void))
{
    for (int i = 0; i < BANKS; i++) {
        changed[i] = TimeMs();
    }
    while (input()) {
        advance();
        drawn = 0;
        if (!step() || failed) {
            return false;
        }
        uint32_t hide = visible & ~drawn;
        for (int i = 0; hide; i++, hide >>= 1) {
            if ((hide & 1) && scene_set_sprite(scene, i, NULL)) {
                return false;
            }
        }
        visible = drawn;
        uint32_t row_bytes = 4 * sizeof cells[0];
        if (first_row < end_row &&
            core_upload(ctx, map, first_row * row_bytes, (const uint8_t *)&cells[first_row * 4],
                        (end_row - first_row) * row_bytes, NULL)) {
            return false;
        }
        first_row = MAP_H;
        end_row = 0;
        CoreFence fence;
        if (!overlay(&fence) || core_wait(ctx, fence, CORE_PUBLISHED, 1000)) {
            return false;
        }
        frame_count++;
    }
    return true;
}

int cart_run(const char *path, bool (*step)(void))
{
    if (!world_load(&world, path) || core_open(CORE_640, 0, &ctx)) {
        return 1;
    }
    bool ok = setup();
    bool sound = ok && !snd_init();
    if (sound) {
        audio = !snd_voice_reserve(4, &effect);
        music = world.song.magic && score_reserve(&player);
        if (music) {
            score_start(&player, &world.song);
        }
    }
    ok = ok && run(step);
    if (music) {
        score_silence(&player);
    }
    if (sound) {
        snd_shutdown();
    }
    return core_close(ctx) || !ok ? 2 : 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
