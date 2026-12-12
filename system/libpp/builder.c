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
    if (p->pairs >= 16) {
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
    if (p->status == CONS32_DEVICE_OK && p->pairs == 0) {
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
    if (rd > 7) {
        return PP_INVALID_WORD;
    }
    return 0x40000000u | rd << 25;
}

static uint32_t sample(uint32_t opcode, uint32_t rd, uint32_t s, uint32_t map)
{
    if (rd > 7 || s > 7 || map > 7) {
        return PP_INVALID_WORD;
    }
    return opcode | rd << 25 | s << 20 | map << 17;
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
    if (ru > 7 || rv > 7) {
        return PP_INVALID_WORD;
    }
    return sample(0x11000000u, rd, s, 0) | ru << 14 | rv << 11;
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

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
