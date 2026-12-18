// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cons32.h>
#include <cons32_gfxcore.h>
#include <cons32_pp.h>
#include <kernel.h>

#define OK(call) do { if ((call) != CONS32_DEVICE_OK) return __LINE__; } while (0)
#define COUNT 256
#define BIAS 0x8f7f80ffu

static PPProgram code;
static CoreView output, source, curves[4];
enum { PACKED_INPUT, BYTE_INPUT, SCALAR_INPUT, TABLE_INPUT };
static uint32_t actual[COUNT], expected[COUNT];
static uint8_t raw[COUNT];

/* Independent element-by-element oracle. Upper elements must be unchanged
 * by a carry or borrow from the preceding element. */
static uint32_t scalar(uint32_t a, uint32_t b, uint32_t op, uint32_t bits)
{
    uint32_t result = 0;
    uint32_t mask = 0xffffffffu >> (32 - bits);
    for (uint32_t i = 0; i < 32; i += bits) {
        uint32_t x = (a >> i) & mask;
        uint32_t y = (b >> i) & mask;
        result |= ((op == PP_ADD ? x + y : x - y) & mask) << i;
    }
    return result;
}

static int verify(CoreContext ctx, uint32_t mode)
{
    CoreProgram program;
    CoreBinding binding;
    CoreFrame frame;
    OK(pp_end(&code));
    OK(core_program(ctx, CORE_PP_V1, code.words, code.pairs, &program));
    OK(core_bind(ctx, program, &binding));
    if (mode == TABLE_INPUT) {
        for (uint32_t i = 0; i < 4; i++) {
            OK(core_bind_table(ctx, binding, i, curves[i]));
        }
    } else if (mode == BYTE_INPUT) {
        OK(core_bind_surface(ctx, binding, 0, source));
    } else if (mode == PACKED_INPUT) {
        OK(core_bind_uniform(ctx, binding, 0, BIAS));
    }
    OK(core_begin(ctx, &frame));
    OK(core_compute(&frame, output, binding, 32));
    OK(core_readback(&frame, 0, sizeof(actual), actual));
    for (uint32_t i = 0; i < COUNT; i++) {
        if (actual[i] != expected[i]) {
            Print("Mismatch %u actual %u expected %u\n", i, actual[i], expected[i]);
            return __LINE__;
        }
    }
    OK(core_drop_binding(ctx, binding));
    OK(core_drop_program(ctx, program));
    return 0;
}

/* Compare the same four independent additions using a scalar sequence
 * or four resident tables. Each trial returns the identical 256 words. */
static int byte_trial(CoreContext ctx, uint32_t op, uint32_t mode)
{
    uint32_t start = TimeEdges();
    pp_begin(&code);
    pp_emit_r(&code, 0, PP_LDX, 1, 0, 0);
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t bias = (BIAS >> (8 * i)) & 255;
        if (mode == TABLE_INPUT) {
            pp_emit_i(&code, 0, PP_REMAP, 2, 1, i);
        } else {
            pp_emit_i(&code, 0, op, 2, 1, bias);
            pp_emit_i(&code, 0, PP_AND, 2, 2, 255);
        }
        if (i) {
            pp_emit_i(&code, 0, PP_SHL, 2, 2, 8 * i);
        }
        pp_emit_r(&code, 0, PP_OR, 3, 3, 2);
    }
    pp_result(&code, 3);
    OK(verify(ctx, mode));
    Print("I8 %s op %u pairs %u checked PP %u ticks\n",
          mode == TABLE_INPUT ? "VTAB" : "scalar", op, code.pairs, TimeEdges() - start);
    return 0;
}

static int compare_bytes(CoreContext ctx, uint32_t op)
{
    OK(byte_trial(ctx, op, SCALAR_INPUT));
    CoreResource memory;
    CoreSurface s = {0, COUNT, 1, COUNT, 8, CORE_VRAM, 0, 0};
    uint32_t start = TimeEdges();
    OK(core_alloc(ctx, CORE_VRAM, 4 * COUNT, 0, &memory));
    for (uint32_t i = 0; i < 4; i++) {
        s.offset = i * COUNT;
        for (uint32_t v = 0; v < COUNT; v++) {
            uint32_t bias = (BIAS >> (8 * i)) & 255;
            raw[v] = (uint8_t)(op == PP_ADD ? v + bias : v - bias);
        }
        OK(core_upload(ctx, memory, s.offset, raw, COUNT, NULL));
        OK(core_view(ctx, memory, &s, &curves[i]));
    }
    Print("I8 VTAB setup %u ticks\n", TimeEdges() - start);
    OK(byte_trial(ctx, op, TABLE_INPUT));
    OK(core_release(ctx, memory));
    return 0;
}

static int packed_trial(CoreContext ctx, uint32_t bits, uint32_t op)
{
    uint32_t start = TimeEdges();
    for (uint32_t i = 0; i < COUNT; i++) {
        expected[i] = scalar(i * 0x01010101u, BIAS, op, bits);
    }
    uint32_t cpu = TimeEdges() - start;
    start = TimeEdges();
    pp_begin(&code);
    pp_emit_r(&code, 0, PP_LDX, 1, 0, 0);
    pp_emit_i(&code, 0, PP_SHL, 2, 1, 8);
    pp_emit_r(&code, 0, PP_OR, 1, 1, 2);
    pp_emit_i(&code, 0, PP_SHL, 2, 1, 16);
    pp_emit_r(&code, 0, PP_OR, 1, 1, 2);
    pp_emit_i(&code, 0, PP_LDU, 2, 0, 0);
    pp_packed(&code, op, bits, 1, 1, 2);
    pp_result(&code, 1);
    OK(verify(ctx, PACKED_INPUT));
    Print("I%u op %u pairs %u CPU %u checked PP %u ticks\n",
          bits, op, code.pairs, cpu, TimeEdges() - start);
    if (bits == 8) {
        OK(compare_bytes(ctx, op));
    }
    return 0;
}

static int typed_trial(CoreContext ctx, uint32_t type)
{
    uint32_t bytes = 1u << (type / 2);
    for (uint32_t i = 0; i < COUNT; i++) {
        uint32_t v = 0;
        if (i + bytes <= COUNT) {
            for (uint32_t j = 0; j < bytes; j++) {
                v |= (uint32_t)raw[i + j] << (8 * j);
            }
            if ((type & 1) && raw[i + bytes - 1] >= 128) {
                v |= type == PP_TEX8S ? 0xffffff00u : 0xffff0000u;
            }
        }
        expected[i] = v + 1;
    }
    pp_begin(&code);
    pp_emit_i(&code, pp_numeric(pp_tex_lin(9, 0), type), PP_ADD, 9, 9, 1);
    pp_result(&code, 9);
    return verify(ctx, BYTE_INPUT);
}

int test_numbers(CoreContext ctx)
{
    CoreResource memory;
    CoreSurface out = {0, 1024, 1, 1024, 8, CORE_VRAM, 0, 0};
    CoreSurface in = {1024, COUNT, 1, COUNT, 8, CORE_INPUT, CORE_MANAGED, 0};
    OK(core_alloc(ctx, CORE_VRAM, 1024 + COUNT, 0, &memory));
    OK(core_view(ctx, memory, &out, &output));
    OK(core_view(ctx, memory, &in, &source));
    for (uint32_t i = 0; i < COUNT; i++) {
        raw[i] = (uint8_t)(i * 173 + 91);
    }
    OK(core_upload(ctx, memory, 1024, raw, COUNT, NULL));
    for (uint32_t type = 1; type <= PP_TEX32; type++) {
        OK(typed_trial(ctx, type));
    }
    for (uint32_t bits = 4; bits <= 32; bits *= 2) {
        OK(packed_trial(ctx, bits, PP_ADD));
        OK(packed_trial(ctx, bits, PP_SUB));
    }
    Print("Numerical inputs and packed operations verified\n");
    return 0;
}
