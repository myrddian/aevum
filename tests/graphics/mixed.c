/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <cons32_draw.h>
#include <cons32_gfx2.h>
#include <cons32_pp.h>
#include <cons32_scene2.h>
#include <cons32_text.h>
#include <kernel.h>
#include <string.h>

#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            return __LINE__;                                                                       \
        }                                                                                          \
    } while (0)
#define OK(x) CHECK((x) == CONS32_DEVICE_OK)

typedef struct {
    CoreContext ctx;
    CoreView back, mask, scratch;
    SceneId scene;
    CoreBinding overlay, blend;
    CoreView rows;
    TextRun run;
} Game;

static int world(Game *g)
{
    static uint8_t art[4160];
    CoreContext ctx = g->ctx;
    CoreSurface bytes = {0, 32, 2, 32, 8, CORE_VRAM, 0, 0};
    CoreSurface atlas = {0, 64, 2, 32, 4, CORE_INPUT, 0, 0};
    CoreSurface map = {0, 64, 32, 64, 8, CORE_MAP, 0, 0};
    SceneConfig cfg = {0};
    CoreResource staging, tiles, maps;
    CoreFrame frame;
    CoreFence fence;
    uint32_t done;
    CoreView src;
    memset(art, 0x11, 32);
    memset(art + 32, 0x20, 32);
    for (uint32_t i = 2112; i < sizeof(art); i += 2) {
        art[i] = 1;
    }
    OK(core_alloc(ctx, CORE_VRAM, sizeof(art), 0, &staging));
    OK(core_alloc(ctx, CORE_INPUT, 64, 0, &tiles));
    OK(core_alloc(ctx, CORE_MAP, 4096, 0, &maps));
    OK(core_upload(ctx, staging, 0, art, sizeof(art), &done));
    CHECK(done == sizeof(art));
    OK(core_view(ctx, staging, &bytes, &src));
    OK(core_view(ctx, tiles, &atlas, &cfg.tiles));
    OK(core_begin(ctx, &frame));
    OK(core_load(&frame, cfg.tiles, src));
    for (uint32_t i = 0; i < 2; i++) {
        map.offset = i * 2048;
        bytes = map;
        bytes.offset += 64;
        bytes.space = CORE_VRAM;
        OK(core_view(ctx, staging, &bytes, &src));
        SceneLayer layer = {0, 32, 32, 0, CONS32_SCENE_OPAQUE};
        OK(core_view(ctx, maps, &map, &layer.cells));
        OK(core_load(&frame, layer.cells, src));
        cfg.layers[i] = layer;
    }
    OK(core_submit(&frame, &fence));
    OK(core_wait(ctx, fence, CORE_PUBLISHED, 1000));
    OK(core_release(ctx, staging));
    cfg.layer_count = 2;
    cfg.tile_count = 2;
    cfg.sprite_count = 1;
    OK(scene_attach(ctx, &cfg, &g->scene));
    Cons32SceneSprite sprite = {16, 29, 1, 1, 1, 0, 0};
    OK(scene_set_sprite(g->scene, 0, &sprite));
    return 0;
}

static int effects(Game *g)
{
    CoreContext ctx = g->ctx;
    CoreProgram code;
    CoreBinding layer, sprite;
    PPProgram p;
    uint8_t remap[256] = {0};
    remap[0] = 6;
    remap[2] = 3;
    pp_begin(&p);
    pp_emit(&p, pp_tile_lin(0, 0, 2), pp_key(0, 0));
    pp_emit(&p, pp_nop(), pp_out(0));
    OK(pp_end(&p));
    OK(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &code));
    OK(core_bind(ctx, code, &layer));
    OK(scene_layer_program(g->scene, 1, layer));
    pp_begin(&p);
    pp_emit(&p, pp_spr_lin(0, 0), pp_key(0, 0));
    pp_emit(&p, pp_nop(), pp_alu_i(PP_REMAP, 0, 0, 0));
    pp_emit(&p, pp_nop(), pp_out(0));
    OK(pp_end(&p));
    OK(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &code));
    OK(core_bind(ctx, code, &sprite));
    OK(core_bind_remap(ctx, sprite, 0, remap));
    OK(scene_sprite_program(g->scene, sprite));
    pp_begin(&p);
    pp_emit(&p, pp_tex_lin(0, 0), pp_key(0, 0));
    pp_emit(&p, pp_nop(), pp_alu_i(PP_LDU, 1, 0, 0));
    pp_emit(&p, pp_nop(), pp_out(1));
    OK(pp_end(&p));
    OK(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &code));
    OK(core_bind(ctx, code, &g->overlay));
    OK(core_bind_surface(ctx, g->overlay, 0, g->mask));
    return 0;
}

static int title(Game *g)
{
    static uint8_t rows[4096];
    uint8_t glyph = 9;
    TextFont font;
    CoreResource scratch, texture;
    CoreSurface strip = {0, 8, 16, 8, 8, CORE_VRAM, 0, 0};
    memset(rows + glyph * 16, 0x81, 16);
    OK(text_open(g->ctx, rows, 1, &font));
    OK(text_reserve(font, 1, &g->run));
    OK(text_set(g->run, &glyph, 1));
    OK(core_alloc(g->ctx, CORE_VRAM, 128, 0, &scratch));
    OK(core_alloc(g->ctx, CORE_INPUT, 128, 0, &texture));
    OK(core_view(g->ctx, scratch, &strip, &g->scratch));
    strip.space = CORE_INPUT;
    OK(core_view(g->ctx, texture, &strip, &g->mask));
    return 0;
}

/* ROWTAB temporarily uses a binding needed by the next draw. Exercise all
 * eight inputs and a two-slot program over a band boundary. */
static int row_table(Game *g)
{
    uint32_t values[54];
    for (uint32_t i = 0; i < 54; i++) {
        values[i] = 2 + i % 2;
    }
    CoreResource staging, input;
    CoreSurface s = {0, 4, 54, 4, 8, CORE_VRAM, 0, 0};
    CoreView source;
    CoreContext ctx = g->ctx;
    uint32_t sent;
    CoreFrame frame;
    CoreFence fence;
    OK(core_alloc(ctx, CORE_VRAM, sizeof(values), 0, &staging));
    OK(core_alloc(ctx, CORE_INPUT, sizeof(values), 0, &input));
    OK(core_upload(ctx, staging, 0, (const uint8_t *)values, sizeof(values), &sent));
    OK(core_view(ctx, staging, &s, &source));
    s.space = CORE_INPUT;
    OK(core_view(ctx, input, &s, &g->rows));
    OK(core_begin(ctx, &frame));
    OK(core_load(&frame, g->rows, source));
    OK(core_submit(&frame, &fence));
    OK(core_wait(ctx, fence, CORE_PUBLISHED, 1000));
    OK(core_release(ctx, staging));
    PPProgram p;
    CoreProgram code;
    pp_begin(&p);
    for (uint32_t i = 0; i < 8; i++) {
        pp_emit(&p, pp_tex_lin(0, i), pp_nop());
    }
    pp_emit(&p, pp_dst(0), pp_alu_i(PP_LDU, 1, 0, 27));
    pp_emit(&p, pp_nop(), pp_alu_r(PP_ADD, 0, 0, 1));
    pp_emit(&p, pp_nop(), pp_out(0));
    OK(pp_end(&p));
    OK(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &code));
    OK(core_bind(ctx, code, &g->blend));
    for (uint32_t i = 0; i < 8; i++) {
        OK(core_bind_surface(ctx, g->blend, i, g->mask));
    }
    OK(core_bind_uniform(ctx, g->blend, 27, 1));
    return 0;
}

static int render(Game *g, uint32_t phase)
{
    CoreFrame frame;
    CoreFence fence;
    TextMask mask;
    CoreInk ink = {1, 0, 1, 0};
    CoreRect top = {0, 0, 8, 8};
    CoreRect bottom = {0, 8, 8, 8};
    CoreRect panel = {28, 0, 16, 16};
    uint32_t seq = *CONS32_GFX2_COMMIT_SEQ;
    uint32_t start = TimeEdges();
    OK(core_begin(g->ctx, &frame));
    OK(text_mask(&frame, g->run, &mask));
    OK(draw_expand(&frame, g->scratch, 0, 0, mask.view, mask.area, ink));
    OK(core_load(&frame, g->mask, g->scratch));
    OK(scene_begin_bands(&frame, g->back, g->scene));
    OK(core_bind_uniform(g->ctx, g->overlay, 0, 6));
    OK(core_draw(&frame, g->overlay, top));
    OK(core_bind_uniform(g->ctx, g->overlay, 0, 5));
    OK(core_draw(&frame, g->overlay, bottom));
    CoreRect stripe = {48, 0, 2, 64};
    OK(core_bind_rows(g->ctx, g->blend, g->rows, 27, 1));
    OK(core_draw(&frame, g->blend, stripe));
    OK(core_bind_rows(g->ctx, g->blend, 0, 0, 0));
    stripe.x += 2;
    OK(core_draw(&frame, g->blend, stripe));
    OK(core_end_bands(&frame));
    OK(draw_fill(&frame, g->back, panel, 4, 0));
    ink.fg = 5;
    ink.opaque = 0;
    OK(text_draw(&frame, g->back, g->run, 32, 0, ink));
    CoreMeasure measure;
    OK(core_measure(&frame, &measure));
    CHECK(*CONS32_GFX2_COMMIT_SEQ == seq);
    OK(core_submit(&frame, &fence));
    uint32_t elapsed = TimeEdges() - start;
    CHECK(*CONS32_GFX2_COMMIT_SEQ == seq + 1);
    OK(core_wait(g->ctx, fence, CORE_PUBLISHED, 1000));
    CoreStatus status;
    OK(core_status(g->ctx, &status));
    Print("mixed %u cpu %u device %u estimate %u upload %u\n", phase, elapsed,
          *CONS32_GFX2_FRAME_COST, status.cost, status.uploaded_bytes);
    CHECK(status.cost == *CONS32_GFX2_FRAME_COST);
    CHECK(measure.cost == status.cost && measure.upload_bytes == status.uploaded_bytes);
    CHECK(status.uploaded_bytes == (phase < 2 ? 64u : 0u));
    return 0;
}

int test_mixed(CoreContext ctx)
{
    static const uint32_t colors[] = {0,        0x124578, 0xab2356, 0x775533,
                                      0x009967, 0x765432, 0xffcc00};
    Game game = {0};
    game.ctx = ctx;
    OK(core_palette(ctx, 0, 0, colors, 7));
    OK(core_backbuffer(ctx, CORE_RASTER_BACK, &game.back));
    int result = world(&game);
    if (!result) {
        result = title(&game);
    }
    if (!result) {
        result = effects(&game);
    }
    if (!result) {
        result = row_table(&game);
    }
    for (uint32_t i = 0; i < 3 && !result; i++) {
        result = render(&game, i);
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
