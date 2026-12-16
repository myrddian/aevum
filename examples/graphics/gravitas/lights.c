// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gravitas.h"
#include <cons32_pp.h>
#include <cons32_draw.h>

static CoreView projected, cells, glow;
static CoreBinding project[2], nearest[2], paint;

/* The PP can gather, but cannot scatter stars to arbitrary coordinates.
 * Each 12px cell finds its nearest projected star. VTAB brings all 128
 * coordinate pairs into a single REMAP table without any CPU access. */
static void search(PPProgram *p)
{
    pp_emit_r(p, 0, PP_LDX, 1, 0, 0);
    pp_emit_r(p, 0, PP_LDY, 2, 0, 0);
    pp_emit_i(p, 0, PP_SHL, 1, 1, 2);
    pp_emit_i(p, 0, PP_SHL, 2, 2, 2);
    pp_emit_i(p, 0, PP_ADD, 1, 1, 2);
    pp_emit_i(p, 0, PP_ADD, 2, 2, 22);
    pp_emit_i(p, 0, PP_LDI, 8, 0, 36);
    pp_emit(p, 0, pp_repeat(N));
    pp_emit_i(p, 0, PP_REMAP, 4, 3, 0);
    pp_emit_i(p, 0, PP_ADD, 5, 3, N);
    pp_emit_i(p, 0, PP_REMAP, 5, 5, 0);
    pp_emit_r(p, 0, PP_SUB, 4, 4, 1);
    pp_emit_r(p, 0, PP_SUB, 5, 5, 2);
    pp_emit_r(p, 0, PP_MUL16, 6, 4, 4);
    pp_emit_r(p, 0, PP_MUL16, 7, 5, 5);
    pp_emit_r(p, 0, PP_ADD, 6, 6, 7);
    /* Unsigned MUL16 retains the low half of a signed square. */
    pp_emit_i(p, 0, PP_AND, 6, 6, 65535);
    pp_emit_r(p, 0, PP_CMPLT, 0, 6, 8);
    pp_emit_r(p, 0, PP_SEL, 8, 6, 8);
    pp_emit_r(p, 0, PP_SEL, 11, 3, 11);
    pp_emit_i(p, 0, PP_ADD, 3, 3, 1);
    pp_emit(p, 0, pp_endrep());
    /* Recompute the winning offset once instead of saving it per candidate. */
    pp_emit_i(p, 0, PP_REMAP, 9, 11, 0);
    pp_emit_i(p, 0, PP_ADD, 10, 11, N);
    pp_emit_i(p, 0, PP_REMAP, 10, 10, 0);
    pp_emit_r(p, 0, PP_SUB, 9, 9, 1);
    pp_emit_r(p, 0, PP_SUB, 10, 10, 2);
}

/* Mirror both the tile and the intra-cell offset for negative velocity. */
static void velocity(PPProgram *p, uint32_t axis, uint32_t delta, uint32_t speed)
{
    pp_emit_i(p, 0, PP_LDI, 2, 0, axis);
    pp_load_le(p, speed, 0, 1, 2, 5, 16);
    pp_emit_i(p, 0, PP_SHL, speed, speed, 16);
    pp_emit_i(p, 0, PP_SAR, speed, speed, 18);
    pp_emit_r(p, 0, PP_SUB, 5, 0, speed);
    pp_emit_r(p, 0, PP_SUB, 6, 0, delta);
    pp_emit_i(p, 0, PP_OR, 7, 12, 1024u << axis);
    pp_emit_i(p, 0, PP_CMPLT, 0, speed, 0);
    pp_emit_r(p, 0, PP_SEL, 12, 7, 12);
    pp_emit_r(p, 0, PP_SEL, delta, 6, delta);
    pp_emit_r(p, 0, PP_SEL, speed, 5, speed);
}

static Cons32DeviceStatus map_kernel(CoreProgram *code)
{
    PPProgram p;
    pp_begin(&p);
    search(&p);
    pp_emit_i(&p, 0, PP_SHL, 1, 11, 2);
    pp_emit_i(&p, 0, PP_ADD, 1, 1, 2);
    velocity(&p, 0, 9, 3);
    velocity(&p, 1, 10, 4);
    pp_emit_i(&p, 0, PP_ADD, 9, 9, 8);
    pp_emit_i(&p, 0, PP_ADD, 10, 10, 8);
    pp_emit_i(&p, 0, PP_SHL, 10, 10, 4);
    pp_emit_r(&p, 0, PP_OR, 12, 12, 9);
    pp_emit_r(&p, 0, PP_OR, 12, 12, 10);
    /* Four shapes, short, horizontal, diagonal and vertical. */
    pp_emit_i(&p, 0, PP_SHL, 5, 3, 1);
    pp_emit_i(&p, 0, PP_SHL, 6, 4, 1);
    pp_emit_i(&p, 0, PP_LDI, 7, 0, 256);
    pp_emit_r(&p, 0, PP_CMPLT, 0, 6, 3);
    pp_emit_i(&p, 0, PP_SEL, 7, 7, 512);
    pp_emit_r(&p, 0, PP_CMPLT, 0, 4, 5);
    pp_emit_i(&p, 0, PP_SEL, 7, 7, 768);
    pp_emit_r(&p, 0, PP_ADD, 3, 3, 4);
    pp_emit_i(&p, 0, PP_CMPGE, 0, 3, 840);
    pp_emit_i(&p, 0, PP_SEL, 7, 7, 0);
    pp_emit_r(&p, 0, PP_OR, 12, 12, 7);
    pp_emit_i(&p, 0, PP_LDU, 4, 0, 0);
    pp_emit_i(&p, 0, PP_CMPEQ, 0, 4, COLLISION);
    pp_emit_i(&p, 0, PP_SHL, 11, 11, 5);
    pp_emit_r(&p, 0, PP_SEL, 3, 11, 3);
    pp_emit_i(&p, 0, PP_CMPGE, 0, 3, 2048);
    pp_emit_i(&p, 0, PP_OR, 5, 12, 4096);
    pp_emit_r(&p, 0, PP_SEL, 12, 5, 12);
    pp_emit_i(&p, 0, PP_CMPLT, 0, 8, 36);
    pp_emit_i(&p, 0, PP_SEL, 12, 12, 0);
    pp_result(&p, 12);
    TRY(pp_end(&p));
    return core_program(ctx, CORE_PP_V1, p.words, p.pairs, code);
}

static Cons32DeviceStatus sampler(CoreView map)
{
    CoreResource atlas;
    CoreView tiles;
    CoreSurface tex = {0, 64, 1024, 32, 4, CORE_INPUT, CORE_MANAGED, 0};
    TRY(core_alloc(ctx, CORE_VRAM, sizeof(art.tiles), 0, &atlas));
    TRY(core_upload(ctx, atlas, 0, art.tiles, sizeof(art.tiles), NULL));
    TRY(core_view(ctx, atlas, &tex, &tiles));
    PPProgram p;
    CoreProgram program;
    pp_begin(&p);
    pp_emit_i(&p, pp_tile_aff(1, 0, 1), PP_REMAP, 2, 1, 1);
    pp_result(&p, 2);
    TRY(pp_end(&p));
    TRY(core_program(ctx, CORE_PP_V1, p.words, p.pairs, &program));
    TRY(core_bind(ctx, program, &paint));
    uint8_t light[256] = {0};
    for (uint32_t i = 1; i < 4; i++) {
        light[i] = i << 4;
        light[i + 16] = i << 6;
    }
    light[4] = 240;
    light[20] = 240;
    TRY(core_bind_remap(ctx, paint, 1, light));
    TRY(core_bind_surface(ctx, paint, 0, tiles));
    TRY(core_bind_surface(ctx, paint, 1, map));
    TRY(core_bind_uniform(ctx, paint, 17, 16));
    TRY(core_bind_uniform(ctx, paint, 18, 43691));
    return core_bind_uniform(ctx, paint, 21, 43691);
}

Cons32DeviceStatus lights_init(void)
{
    CoreProgram coords, grid;
    CoreResource table, storage, ink;
    CoreView map;
    CoreSurface pos = {0, 256, 1, 256, 8, CORE_VRAM, 0, 0};
    CoreSurface output = {0, 108, 30, 128, 8, CORE_VRAM, 0, 0};
    CoreSurface input = {0, 128, 32, 128, 8, CORE_MAP, CORE_MANAGED, 0};
    CoreSurface plane = {0, 640, 360, 640, 8, CORE_VRAM, 0, 0};
    TRY(core_alloc(ctx, CORE_VRAM, 256, 0, &table));
    TRY(core_view(ctx, table, &pos, &projected));
    TRY(core_alloc(ctx, CORE_VRAM, 4096, 0, &storage));
    TRY(core_view(ctx, storage, &output, &cells));
    TRY(core_view(ctx, storage, &input, &map));
    TRY(core_alloc(ctx, CORE_VRAM, 640 * 360, 0, &ink));
    TRY(core_view(ctx, ink, &plane, &glow));
    TRY(project_kernel(&coords, false));
    TRY(map_kernel(&grid));
    for (uint32_t i = 0; i < 2; i++) {
        TRY(core_bind(ctx, coords, &project[i]));
        TRY(core_bind_surface(ctx, project[i], 0, state_view[i]));
        TRY(core_bind(ctx, grid, &nearest[i]));
        TRY(core_bind_surface(ctx, nearest[i], 0, state_view[i]));
        TRY(core_bind_table(ctx, nearest[i], 0, projected));
    }
    return sampler(map);
}

Cons32DeviceStatus lights(CoreFrame *frame, uint32_t bank, CoreView back)
{
    TRY(core_bind_uniform(ctx, nearest[bank], 0, sim.scene));
    TRY(core_compute(frame, projected, project[bank], 8));
    TRY(core_compute(frame, cells, nearest[bank], 16));
    TRY(core_compute(frame, glow, paint, 8));
    CoreRect all = {0, 0, 640, 360};
    return draw_key(frame, back, 0, 60, glow, all, 0, 3);
}
