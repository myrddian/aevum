/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "encoding.h"

#define PP_INVALID_WORD 0xffffffffu

void pp_begin(PPProgram *p)
{
    p->pairs = 0;
    p->status = CONS32_DEVICE_OK;
}

void pp_emit(PPProgram *p, uint32_t fetch, uint32_t alu)
{
    if (p->status != CONS32_DEVICE_OK) {
        return;
    }
    if (p->pairs >= 256) {
        p->status = CONS32_DEVICE_NO_SPACE;
        return;
    }
    if (!pp_pair_valid(fetch, alu)) {
        p->status = CONS32_DEVICE_INVALID;
        return;
    }
    p->words[p->pairs * 2] = fetch;
    p->words[p->pairs * 2 + 1] = alu;
    p->pairs++;
}

Cons32DeviceStatus pp_end(PPProgram *p)
{
    if (p->status == CONS32_DEVICE_OK && !pp_length(p->words, p->pairs)) {
        p->status = CONS32_DEVICE_INVALID;
    }
    return p->status;
}

uint32_t pp_nop(void)
{
    return 0;
}

uint32_t pp_dst(uint32_t rd)
{
    if (rd > 15) {
        return PP_INVALID_WORD;
    }
    return 0x40000000u | (rd & 7u) << 25 | (rd & 8u) << 7;
}

static uint32_t sample(uint32_t opcode, uint32_t rd, uint32_t s, uint32_t map)
{
    if (rd > 15 || s > 7 || map > 7) {
        return PP_INVALID_WORD;
    }
    return opcode | (rd & 7u) << 25 | (rd & 8u) << 7 | s << 20 | map << 17;
}

uint32_t pp_tex_lin(uint32_t rd, uint32_t s)
{
    return sample(0x10000000u, rd, s, 0);
}

uint32_t pp_tex_aff(uint32_t rd, uint32_t s)
{
    return sample(0x10800000u, rd, s, 0);
}

uint32_t pp_tex_reg(uint32_t rd, uint32_t s, uint32_t ru, uint32_t rv)
{
    if (ru > 15 || rv > 15) {
        return PP_INVALID_WORD;
    }
    return sample(0x11000000u, rd, s, 0) | (ru & 7u) << 14 | (rv & 7u) << 11 |
           (ru & 8u) << 6 | (rv & 8u) << 5;
}

uint32_t pp_numeric(uint32_t tex, uint32_t type)
{
    if ((tex >> 28) != 1 || (tex & 0xe0000u) || type > PP_TEX32 || !pp_pair_valid(tex, 0)) {
        return PP_INVALID_WORD;
    }
    return tex | (type << 17);
}

uint32_t pp_tile_lin(uint32_t rd, uint32_t s, uint32_t map)
{
    return sample(0x20000000u, rd, s, map);
}

uint32_t pp_tile_aff(uint32_t rd, uint32_t s, uint32_t map)
{
    return sample(0x20800000u, rd, s, map);
}

uint32_t pp_spr_lin(uint32_t rd, uint32_t s)
{
    return sample(0x30000000u, rd, s, 0);
}

uint32_t pp_spr_aff(uint32_t rd, uint32_t s)
{
    return sample(0x30800000u, rd, s, 0);
}

uint32_t pp_alu_r(uint32_t op, uint32_t rd, uint32_t ra, uint32_t rb)
{
    if (!pp_operands_valid(op, rd, ra, rb, false)) {
        return PP_INVALID_WORD;
    }
    return op << 26 | rd << 23 | ra << 20 | rb << 16;
}

uint32_t pp_alu_i(uint32_t op, uint32_t rd, uint32_t ra, uint32_t imm)
{
    if (!pp_operands_valid(op, rd, ra, imm, true)) {
        return PP_INVALID_WORD;
    }
    return op << 26 | rd << 23 | ra << 20 | 0x80000u | imm;
}

uint32_t pp_key(uint32_t ra, uint32_t imm)
{
    return pp_alu_i(PP_KEY, 0, ra, imm);
}

uint32_t pp_out(uint32_t ra)
{
    if (ra > 7) {
        return PP_INVALID_WORD;
    }
    return 0x5c000000u | ra << 20;
}

uint32_t pp_repeat(uint32_t count)
{
    return count && count <= 256 ? 0x60000000u | (count - 1) : PP_INVALID_WORD;
}

uint32_t pp_endrep(void)
{
    return 0x64000000u;
}

void pp_emit_out(PPProgram *p, uint32_t fetch, uint32_t ra)
{
    pp_emit(p, fetch | (ra & 8u) << 3, ra < 16 ? pp_out(ra & 7u) : PP_INVALID_WORD);
}

void pp_result(PPProgram *p, uint32_t ra)
{
    pp_emit(p, (ra & 8u) << 3, ra < 16 ? 0x68000000u | (ra & 7u) << 20 : PP_INVALID_WORD);
}

void pp_emit_r(PPProgram *p, uint32_t fetch, uint32_t op, uint32_t rd, uint32_t ra, uint32_t rb)
{
    uint32_t hi = (rd & 8u) << 4 | (ra & 8u) << 3 | (rb & 8u) << 2;
    uint32_t alu = (rd | ra | rb) < 16 ? pp_alu_r(op, rd & 7u, ra & 7u, rb & 7u) : PP_INVALID_WORD;
    pp_emit(p, fetch | hi, alu);
}

void pp_emit_i(PPProgram *p, uint32_t fetch, uint32_t op, uint32_t rd, uint32_t ra, uint32_t imm)
{
    uint32_t hi = (rd & 8u) << 4 | (ra & 8u) << 3;
    uint32_t alu = (rd | ra) < 16 ? pp_alu_i(op, rd & 7u, ra & 7u, imm) : PP_INVALID_WORD;
    pp_emit(p, fetch | hi, alu);
}

/* REG observes x before the paired increment. Keep both coordinates
 * intact for callers and use just one temporary for the upper bytes. */
void pp_load_le(PPProgram *p, uint32_t rd, uint32_t s, uint32_t x, uint32_t y,
                uint32_t tmp, uint32_t bits)
{
    if ((bits != 16 && bits != 32) || rd == tmp || rd == x || rd == y ||
        tmp == x || tmp == y || x == y) {
        pp_emit(p, PP_INVALID_WORD, 0);
        return;
    }
    pp_emit_i(p, pp_tex_reg(rd, s, x, y), PP_ADD, x, x, 1);
    for (uint32_t shift = 8; shift < bits; shift += 8) {
        pp_emit_i(p, pp_tex_reg(tmp, s, x, y), PP_SHL, tmp, tmp, shift);
        pp_emit_r(p, 0, PP_OR, rd, rd, tmp);
        if (shift + 8 < bits) {
            pp_emit_i(p, 0, PP_ADD, x, x, 1);
        }
    }
    pp_emit_i(p, 0, PP_SUB, x, x, bits / 8 - 1);
}

/* Separate each field's high bit before addition. For subtraction bias
 * the minuend by one high bit so no borrow escapes into the next field.
 * The last XOR restores the parity of the original high bits. */
void pp_packed(PPProgram *p, uint32_t op, uint32_t bits, uint32_t rd, uint32_t a, uint32_t b)
{
    if ((op != PP_ADD && op != PP_SUB) || rd >= 12 || a >= 12 || b >= 12 ||
        (bits != 4 && bits != 8 && bits != 16 && bits != 32)) {
        pp_emit(p, PP_INVALID_WORD, 0);
        return;
    }
    if (bits == 32) {
        pp_emit_r(p, 0, op, rd, a, b);
        return;
    }
    uint32_t high = bits == 4 ? 0x8888u : bits == 8 ? 0x8080u : 0x8000u;
    pp_emit_i(p, 0, PP_LDI, 12, 0, high);
    pp_emit_i(p, 0, PP_SHL, 12, 12, 16);
    pp_emit_i(p, 0, PP_OR, 12, 12, high);
    pp_emit_r(p, 0, PP_XOR, 13, a, b);
    pp_emit_r(p, 0, PP_AND, 13, 13, 12);
    pp_emit_r(p, 0, PP_AND, 14, b, 12);
    pp_emit_r(p, 0, PP_XOR, 14, b, 14);
    if (op == PP_SUB) {
        pp_emit_r(p, 0, PP_OR, 15, a, 12);
        pp_emit_r(p, 0, PP_XOR, 13, 13, 12);
    } else {
        pp_emit_r(p, 0, PP_AND, 15, a, 12);
        pp_emit_r(p, 0, PP_XOR, 15, a, 15);
    }
    pp_emit_r(p, 0, op, 15, 15, 14);
    pp_emit_r(p, 0, PP_XOR, rd, 15, 13);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
