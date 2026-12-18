/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32_pp.h>

#include "gfx2_draw_test.h"
#include "gfx2_pp.h"

#include <stdio.h>

static void validate(PPProgram *p)
{
    DrawSet set;
    draw_set_reset(&set);
    assert(pp_end(p) == CONS32_DEVICE_OK);
    draw_set_program(&set, 36, p->words, p->pairs);
    Gfx2Cp cp = {.set = draw_set_bytes(&set)};
    assert(gfx2_program_decode(&cp, 36, p->pairs, true) == GFX2_VALID);
}

static void test_constructors(void)
{
    PPProgram p;
    pp_begin(&p);
    pp_emit(&p, pp_nop(), pp_nop());
    pp_emit(&p, pp_tex_lin(1, 2), pp_alu_i(PP_REMAP, 1, 4, 3));
    pp_emit(&p, pp_tex_aff(2, 3), pp_alu_i(PP_LDI, 2, 0, 65535));
    pp_emit(&p, pp_tex_reg(3, 4, 7, 6), pp_alu_i(PP_LDU, 3, 0, 27));
    pp_emit(&p, pp_tile_lin(4, 5, 6), pp_alu_r(PP_LDX, 4, 0, 0));
    pp_emit(&p, pp_tile_aff(5, 6, 7), pp_alu_r(PP_LDY, 5, 0, 0));
    pp_emit(&p, pp_spr_lin(6, 7), pp_key(6, 65535));
    pp_emit(&p, pp_spr_aff(7, 1), pp_out(7));
    pp_emit(&p, pp_dst(7), pp_out(6));
    const uint32_t expected[] = {0,          0,          0x12200000, 0x48c80003, 0x14b00000,
                                 0x4d08ffff, 0x1741f000, 0x5188001b, 0x285c0000, 0x56000000,
                                 0x2aee0000, 0x5a800000, 0x3c700000, 0x4068ffff, 0x3e900000,
                                 0x5c700000, 0x4e000000, 0x5c600000};
    validate(&p);
    assert(p.pairs == 9 && memcmp(p.words, expected, sizeof(expected)) == 0);
    for (uint32_t op = PP_ADD; op <= PP_BANK; op++) {
        uint32_t rd = op >= PP_CMPEQ && op <= PP_KEY ? 0 : 7;
        pp_begin(&p);
        pp_emit(&p, pp_nop(), pp_alu_r(op, rd, 6, 5));
        pp_emit(&p, pp_nop(), pp_alu_i(op, rd, 6, 65535));
        validate(&p);
        assert(p.words[1] == GFX2_ALU(op, rd, 6, 5));
        assert(p.words[3] == GFX2_ALUI(op, rd, 6, 65535));
    }
}

static void test_bad_operands(void)
{
    assert(pp_numeric(pp_tex_reg(1, 0, 0, 3), PP_TEX16) == 0x13041800);
    assert(pp_numeric(pp_tex_aff(0, 0), PP_TEX32) == 0x10880000);
    assert(pp_numeric(pp_tex_lin(0, 0), PP_TEX8S) == 0x10020000);
    const uint32_t invalid[] = {pp_numeric(pp_dst(1), PP_TEX16),
                                pp_numeric(pp_tex_lin(1, 0), 5),
                                pp_tex_lin(16, 0),
                                pp_tex_aff(0, 8),
                                pp_dst(16),
                                pp_out(8),
                                pp_tile_lin(0, 1, 8),
                                pp_tex_reg(0, 1, 16, 2),
                                pp_tex_reg(0, 1, 2, 16),
                                pp_spr_lin(0xffffffff, 0),
                                pp_alu_i(PP_LDU, 0, 0, 28),
                                pp_alu_i(PP_REMAP, 0, 1, 4),
                                pp_key(0, 65536),
                                pp_alu_r(PP_KEY, 1, 0, 0),
                                pp_alu_i(PP_LDI, 0, 1, 0),
                                pp_alu_r(PP_LDU, 0, 0, 0),
                                pp_alu_r(PP_LDX, 0, 0, 1),
                                pp_alu_i(PP_LDY, 0, 0, 0),
                                pp_alu_r(PP_BANK, 0, 1, 8),
                                pp_alu_r(0, 0, 0, 0),
                                pp_alu_r(0x17, 0, 0, 0),
                                pp_alu_i(0x41, 0, 0, 0)};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        assert(invalid[i] == 0xffffffffu);
    }
}

/* Check the builder against the independent device pre-pass. Each field bit
 * is flipped in turn for every opcode, mode and immediate flag. */
static void check_pair(uint32_t fetch, uint32_t alu)
{
    static uint8_t set[CONS32_V2_SET_BYTES];
    uint8_t *code = set + CONS32_V2_LIST_BYTES + 32 * 64;
    gfx2_le_put(code, fetch);
    gfx2_le_put(code + 4, alu);
    Gfx2Cp cp = {.set = set};
    bool valid = gfx2_program_decode(&cp, 32, 1, true) == GFX2_VALID;
    PPProgram p;
    pp_begin(&p);
    pp_emit(&p, fetch, alu);
    assert(pp_end(&p) == (valid ? CONS32_DEVICE_OK : CONS32_DEVICE_INVALID));
    assert(!valid || p.pairs == 1);
    if (valid) {
        assert(p.words[0] == fetch && p.words[1] == alu);
    }
}

static void test_raw(void)
{
    for (uint32_t op = 0; op < 16; op++) {
        for (uint32_t mode = 0; mode < 4; mode++) {
            uint32_t word = op << 28 | mode << 23;
            check_pair(word, 0);
            for (uint32_t bit = 0; bit < 28; bit++) {
                check_pair(word ^ (1u << bit), 0);
            }
        }
    }
    for (uint32_t op = 0; op < 64; op++) {
        for (uint32_t imm = 0; imm < 2; imm++) {
            uint32_t word = op << 26 | imm << 19;
            check_pair(0, word);
            for (uint32_t bit = 0; bit < 26; bit++) {
                check_pair(0, word ^ (1u << bit));
            }
        }
    }
    check_pair(0, 0x5008001c);
}

static void test_limits(void)
{
    struct {
        uint32_t before;
        PPProgram p;
        uint32_t after;
    } guard = {0xfeed, {{0}, 0, 0}, 0xbeef};
    PPProgram *p = &guard.p;
    PPProgram other;
    assert(sizeof(PPProgram) == 2056);
    pp_begin(p);
    assert(pp_end(p) == CONS32_DEVICE_INVALID);
    pp_begin(p);
    pp_begin(&other);
    pp_emit(&other, 0, pp_out(5));
    for (uint32_t i = 0; i < 256; i++) {
        pp_emit(p, pp_dst(i % 8), pp_out(i % 8));
        assert(p->pairs == i + 1);
        if (i == 0 || i == 7 || i == 8 || i == 15 || i == 16 || i == 255) {
            PPProgram snapshot = *p;
            validate(&snapshot);
        }
    }
    uint32_t saved[512];
    memcpy(saved, p->words, sizeof(saved));
    pp_emit(p, 0, 0);
    pp_emit(p, 0xffffffff, 0);
    assert(pp_end(p) == CONS32_DEVICE_NO_SPACE && p->pairs == 256);
    assert(memcmp(saved, p->words, sizeof(saved)) == 0);
    assert(guard.before == 0xfeed && guard.after == 0xbeef);
    pp_begin(p);
    pp_emit(p, pp_nop(), pp_key(0, 65536));
    pp_emit(p, pp_nop(), pp_out(0));
    assert(pp_end(p) == CONS32_DEVICE_INVALID && p->pairs == 0);
    pp_begin(p);
    pp_emit(p, pp_dst(0), pp_out(0));
    validate(p);
    validate(&other);
    assert(other.pairs == 1 && other.words[1] == 0x5c500000);
}

/* Both literal and assembled programs use identical inputs. The tunnel uses
 * a wrapped miniature texture, angle x, depth 16*y+x and offsets 1 and 2. */
static void run_pixels(const uint32_t *words, uint32_t pairs, bool tunnel, uint8_t *pixels)
{
    DrawSet set;
    draw_set_reset(&set);
    draw_set_program(&set, 36, words, pairs);
    draw_set_surface(&set, 2, 0, SIZE(16, 8), 8, 0x80000112);
    draw_set_surface(&set, 3, 64, SIZE(16, 8), 16, SURFACE_INPUT);
    draw_set_surface(&set, 4, 192, SIZE(16, 8), 16, SURFACE_INPUT);
    const uint32_t list[] = {SURF(0, 2),
                             SURF(1, 3),
                             SURF(2, 4),
                             0x12010000,
                             1,
                             0x12010001,
                             2,
                             BANDS1,
                             3,
                             PROG_BACKDROP,
                             DRAW,
                             0,
                             SIZE(16, 8),
                             0x11000024 | (pairs - 1) << 8,
                             DRAW,
                             0,
                             SIZE(16, 8),
                             ENDB,
                             0};
    draw_set_list(&set, list, sizeof(list) / sizeof(list[0]));
    uint8_t *state = gfx2_machine();
    draw_set_put(&set, state);
    uint8_t *input = gfx2_tram_input(state);
    for (uint32_t i = 0; i < 128; i++) {
        uint32_t texel = (i % 16 + 2 * (i / 16)) % 16;
        input[i / 2] |= (uint8_t)(texel << (4 * (i % 2)));
        input[64 + i] = i % 16;
        input[192 + i] = i;
    }
    assert(gfx2_commit(state) == 0);
    gfx2_run_frame(state);
    assert(gfx2_reg(state, COMMIT_COST) == gfx2_reg(state, FRAME_COST));
    memcpy(pixels, gfx2_vram(state) + TARGET_BASE, 128);
    for (uint32_t i = 0; i < 128; i++) {
        uint32_t x = tunnel ? i % 16 + 1 : i % 16;
        uint32_t y = tunnel ? (i + 2) % 8 : i / 16;
        uint32_t texel = (x + 2 * y) % 16;
        uint32_t bank = 16 * (i / 16);
        uint32_t expected = tunnel ? (texel ? bank + texel : 0) : (texel ? texel : 7);
        assert(pixels[i] == expected);
    }
    gfx2_free(state);
}

static void test_program(PPProgram *p, const uint32_t *raw, uint32_t pairs, bool tunnel)
{
    uint8_t built[128], literal[128];
    validate(p);
    assert(p->pairs == pairs && memcmp(p->words, raw, pairs * 8) == 0);
    run_pixels(p->words, p->pairs, tunnel, built);
    run_pixels(raw, pairs, tunnel, literal);
    assert(memcmp(built, literal, sizeof(built)) == 0);
}

static void test_programs(void)
{
    const uint32_t keyed[] = {0x10000000, 0x40080000, 0, 0x5c000000};
    /* Independent literal vector from examples/graphics/flux/v2.c. */
    const uint32_t flux[] = {0x10100000, 0x51080000, 0x12200000, 0x04020000, 0,
                             0x1e980004, 0,          0x51880001, 0,          0x04930000,
                             0x19000800, 0x46450000, 0,          0x5c400000};
    PPProgram p;
    pp_begin(&p);
    pp_emit(&p, pp_tex_lin(0, 0), pp_key(0, 0));
    pp_emit(&p, pp_nop(), pp_out(0));
    test_program(&p, keyed, 2, false);
    pp_begin(&p);
    pp_emit(&p, pp_tex_lin(0, 1), pp_alu_i(PP_LDU, 2, 0, 0));
    pp_emit(&p, pp_tex_lin(1, 2), pp_alu_r(PP_ADD, 0, 0, 2));
    pp_emit(&p, pp_nop(), pp_alu_i(PP_SHR, 5, 1, 4));
    pp_emit(&p, pp_nop(), pp_alu_i(PP_LDU, 3, 0, 1));
    pp_emit(&p, pp_nop(), pp_alu_r(PP_ADD, 1, 1, 3));
    pp_emit(&p, pp_tex_reg(4, 0, 0, 1), pp_alu_r(PP_BANK, 4, 4, 5));
    pp_emit(&p, pp_nop(), pp_out(4));
    test_program(&p, flux, 7, true);
}

static void test_extended(void)
{
    PPProgram p;
    pp_begin(&p);
    pp_emit(&p, 0, pp_repeat(256));
    pp_emit_r(&p, pp_tex_reg(15, 0, 8, 7), PP_ADD, 15, 15, 8);
    pp_emit(&p, 0, pp_endrep());
    pp_result(&p, 15);
    validate(&p);
    assert(p.words[2] == 0x1f003ee0 && p.words[3] == 0x07f00000);
    pp_emit(&p, 0, 0);
    assert(pp_end(&p) == CONS32_DEVICE_INVALID);
    pp_begin(&p);
    pp_emit_out(&p, pp_tex_lin(15, 0), 15);
    validate(&p);
    assert(p.words[0] == 0x1e000440 && p.words[1] == 0x5c700000);
    pp_begin(&p);
    pp_emit(&p, 0, pp_repeat(2));
    pp_emit(&p, 0, pp_endrep());
    assert(pp_end(&p) == CONS32_DEVICE_INVALID);
    assert(pp_repeat(0) == UINT32_MAX && pp_repeat(257) == UINT32_MAX);
}

static void test_load_le(void)
{
    PPProgram p;
    for (uint32_t bits = 16; bits <= 32; bits *= 2) {
        pp_begin(&p);
        pp_load_le(&p, 15, 7, 8, 9, 10, bits);
        assert(p.pairs == (bits == 16 ? 4u : 10u));
        pp_result(&p, 15);
        assert(pp_end(&p) == CONS32_DEVICE_OK);
    }
    pp_begin(&p);
    pp_load_le(&p, 1, 0, 2, 3, 2, 16);
    assert(pp_end(&p) == CONS32_DEVICE_INVALID);
    pp_begin(&p);
    pp_load_le(&p, 1, 0, 2, 3, 4, 24);
    assert(pp_end(&p) == CONS32_DEVICE_INVALID);
}

int main(void)
{
    test_load_le();
    test_constructors();
    test_bad_operands();
    test_raw();
    test_limits();
    test_extended();
    test_programs();
    puts("LIBPP tests passed");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
