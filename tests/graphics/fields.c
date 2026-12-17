// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

/* Run PPCHECK fields on a compact PP64. Store a radial field in VRAM,
 * then illuminate its horizontal edges in a separate rendering pass. */
#include <cons32.h>
#include <cons32_gfxcore.h>
#include <cons32_pp.h>
#include <kernel.h>

#define OK(call) do { if ((call) != CONS32_DEVICE_OK) return __LINE__; } while (0)

typedef struct {
    CoreView curve, palette, accent;
} Material;

static Material materials[2];
static CoreBinding producer, filter;
static CoreView field, screen;
static PPProgram code;

static int material(CoreContext ctx, uint32_t index)
{
    CoreResource storage;
    Material *m = &materials[index];
    CoreSurface colors = {0, 1024, 1, 1024, 8, CORE_VRAM, 0, 0};
    CoreSurface curve = {1024, 256, 1, 256, 8, CORE_VRAM, 0, 0};
    uint32_t rgb[256];
    uint8_t values[256];
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t t = i < 128 ? i : 255 - i;
        values[i] = index ? t * t / 64 : 2 * t;
        uint32_t glow = i * i / 255;
        rgb[i] = index ? (i << 16) | (glow << 8) | (i / 3) :
                         (glow << 16) | (i << 8) | (64 + i * 3 / 4);
    }
    OK(core_alloc(ctx, CORE_VRAM, 1280, 0, &storage));
    OK(core_upload(ctx, storage, 0, (uint8_t *)rgb, 1024, NULL));
    OK(core_upload(ctx, storage, 1024, values, 256, NULL));
    OK(core_view(ctx, storage, &colors, &m->palette));
    OK(core_view(ctx, storage, &curve, &m->curve));
    colors.offset = 960;
    colors.width = 64;
    OK(core_view(ctx, storage, &colors, &m->accent));
    return 0;
}

static int prepare_field(CoreContext ctx)
{
    CoreProgram program;
    CoreResource memory;
    CoreView input;
    CoreSurface s = {0, 256, 128, 256, 8, CORE_VRAM, 0, 0};
    OK(core_alloc(ctx, CORE_VRAM, 32768, 0, &memory));
    OK(core_view(ctx, memory, &s, &field));
    s.space = CORE_INPUT;
    s.flags = CORE_WRAP | CORE_MANAGED;
    OK(core_view(ctx, memory, &s, &input));
    OK(core_backbuffer(ctx, CORE_RASTER_BACK, &screen));

    pp_begin(&code);
    pp_emit_r(&code, 0, PP_LDX, 1, 0, 0);
    pp_emit_r(&code, 0, PP_LDY, 2, 0, 0);
    pp_emit_i(&code, 0, PP_SUB, 1, 1, 128);
    pp_emit_i(&code, 0, PP_SUB, 2, 2, 64);
    pp_emit_r(&code, 0, PP_MUL16, 1, 1, 1);
    pp_emit_r(&code, 0, PP_MUL16, 2, 2, 2);
    pp_emit_r(&code, 0, PP_ADD, 1, 1, 2);
    pp_emit_i(&code, 0, PP_SHR, 1, 1, 4);
    pp_emit_i(&code, 0, PP_LDU, 2, 0, 0);
    pp_emit_r(&code, 0, PP_ADD, 1, 1, 2);
    pp_emit_i(&code, 0, PP_REMAP, 1, 1, 0);
    pp_result(&code, 1);
    OK(pp_end(&code));
    OK(core_program(ctx, CORE_PP_V1, code.words, code.pairs, &program));
    OK(core_bind(ctx, program, &producer));

    pp_begin(&code);
    pp_emit_r(&code, pp_tex_lin(3, 0), PP_LDX, 1, 0, 0);
    pp_emit_r(&code, 0, PP_LDY, 2, 0, 0);
    pp_emit_i(&code, 0, PP_ADD, 1, 1, 1);
    pp_emit_r(&code, pp_tex_reg(4, 0, 1, 2), PP_SUB, 5, 4, 3);
    pp_emit_r(&code, 0, PP_SUB, 6, 3, 4);
    pp_emit_r(&code, 0, PP_MAX, 5, 5, 6);
    pp_emit_i(&code, 0, PP_SHL, 5, 5, 2);
    pp_emit_i(&code, 0, PP_SHR, 3, 3, 1);
    pp_emit_r(&code, 0, PP_ADD, 5, 5, 3);
    pp_emit_i(&code, 0, PP_MIN, 5, 5, 255);
    pp_emit_out(&code, 0, 5);
    OK(pp_end(&code));
    OK(core_program(ctx, CORE_PP_V1, code.words, code.pairs, &program));
    OK(core_bind(ctx, program, &filter));
    OK(core_bind_surface(ctx, filter, 0, input));
    return 0;
}

int test_fields(CoreContext ctx)
{
    OK(material(ctx, 0));
    OK(material(ctx, 1));
    OK(prepare_field(ctx));
    for (uint32_t i = 0; i < 16; i++) {
        CoreFrame frame;
        CoreFence fence;
        CoreRect full = {0, 0, 640, 480};
        uint32_t m = (i / 4) & 1;
        OK(core_bind_table(ctx, producer, 0, materials[m].curve));
        OK(core_bind_uniform(ctx, producer, 0, i * 16));
        OK(core_begin(ctx, &frame));
        if (!(i & 3)) {
            OK(core_palette_load(&frame, materials[m].palette, CORE_PALETTE_ALL));
        } else {
            OK(core_palette_load(&frame, materials[m ^ (i & 1)].accent, 15));
        }
        OK(core_compute(&frame, field, producer, 8));
        OK(core_begin_bands(&frame, screen, 0));
        OK(core_draw(&frame, filter, full));
        OK(core_end_bands(&frame));
        OK(core_submit(&frame, &fence));
        OK(core_wait(ctx, fence, CORE_PUBLISHED, 3000));
    }
    Print("Fields published\n");
    return 0;
}
