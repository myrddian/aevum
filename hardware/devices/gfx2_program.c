/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_pp.h"

/* Programs of pixel-processor ISA v1 (§Program words, §Fetch charges, §Validation): word access,
 * the static check PROG makes, the charge r and the binding check a draw makes. Every check
 * reads descriptor words and CP state only, never device memory (ruling T13). */

#define PROGRAM_SLOT_LAST UINT32_C(255)
#define FORMAT_4BPP 2u
#define FORMAT_8BPP 3u

/* FETCH fields. A field a fetch does not use, and bits 10:0, must be zero (ruling D4). */
#define FETCH_FOP UINT32_C(0xf0000000)
#define FETCH_RD UINT32_C(0x0e000000)
#define FETCH_CM UINT32_C(0x01800000)
#define FETCH_S UINT32_C(0x00700000)
#define FETCH_M UINT32_C(0x000e0000)
#define FETCH_REGS UINT32_C(0x0001f800) /* ru and rv. */

/* ALU fields. Operand b is rb with I clear and the immediate with I set. */
#define ALU_AOP UINT32_C(0xfc000000)
#define ALU_RD UINT32_C(0x03800000)
#define ALU_RA UINT32_C(0x00700000)
#define ALU_I UINT32_C(0x00080000)
#define ALU_RB UINT32_C(0x00070000)
#define ALU_IMM UINT32_C(0x0000ffff)

/* The fields each AOP uses (ruling D4). USES_IMM means I must be set and b is the immediate. */
enum { USES_RD = 1, USES_RA = 2, USES_B = 4, USES_IMM = 8 };

static const uint8_t alu_uses[GFX2_AOP_COUNT] = {
    [GFX2_AOP_NOP] = 0,
    [GFX2_AOP_ADD] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_SUB] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_AND] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_OR] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_XOR] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_SHL] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_SHR] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_SAR] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_MUL16] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_MIN] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_MAX] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_SEL] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_CMPEQ] = USES_RA | USES_B,
    [GFX2_AOP_CMPLT] = USES_RA | USES_B,
    [GFX2_AOP_CMPGE] = USES_RA | USES_B,
    [GFX2_AOP_KEY] = USES_RA | USES_B,
    [GFX2_AOP_BANK] = USES_RD | USES_RA | USES_B,
    [GFX2_AOP_REMAP] = USES_RD | USES_RA | USES_IMM,
    [GFX2_AOP_LDI] = USES_RD | USES_IMM,
    [GFX2_AOP_LDU] = USES_RD | USES_IMM,
    [GFX2_AOP_LDX] = USES_RD,
    [GFX2_AOP_LDY] = USES_RD,
    [GFX2_AOP_OUT] = USES_RA,
};

Gfx2PpWord gfx2_program_word(const uint8_t *set, uint32_t first, uint32_t j)
{
    uint32_t slot = first + j / GFX2_PROGRAM_WORDS_PER_SLOT;
    uint32_t word = 2 * (j % GFX2_PROGRAM_WORDS_PER_SLOT);
    Gfx2PpWord result = {gfx2_slot_word(set, slot, word), gfx2_slot_word(set, slot, word + 1)};
    return result;
}

/* CM is 0 to 2 for TEX and 0 to 1 for TILE and SPR. ru and rv are used by REG only. */
static bool fetch_valid(uint32_t word)
{
    uint32_t cm = GFX2_FETCH_CM(word);
    uint32_t used = FETCH_FOP;
    uint32_t cm_max = GFX2_CM_LIN;
    switch (GFX2_FETCH_FOP(word)) {
    case GFX2_FOP_NOP:
        break;
    case GFX2_FOP_TEX:
        if (GFX2_FETCH_M(word) > 4) {
            return false;
        }
        used |= FETCH_RD | FETCH_CM | FETCH_S | FETCH_M | (cm == GFX2_CM_REG ? FETCH_REGS : 0);
        cm_max = GFX2_CM_REG;
        break;
    case GFX2_FOP_TILE:
        used |= FETCH_RD | FETCH_CM | FETCH_S | FETCH_M;
        cm_max = GFX2_CM_AFF;
        break;
    case GFX2_FOP_SPR:
        used |= FETCH_RD | FETCH_CM | FETCH_S;
        cm_max = GFX2_CM_AFF;
        break;
    case GFX2_FOP_DST:
        used |= FETCH_RD;
        break;
    default:
        return false;
    }
    return (word & ~used) == 0 && cm <= cm_max;
}

/* The largest immediate an operation accepts: a remap table 0-3, a uniform U0-U27. */
static uint32_t alu_immediate_max(uint32_t aop)
{
    switch (aop) {
    case GFX2_AOP_REMAP:
        return 3;
    case GFX2_AOP_LDU:
        return 27;
    default:
        return ALU_IMM;
    }
}

static bool alu_valid(uint32_t word)
{
    uint32_t aop = GFX2_ALU_AOP(word);
    if (aop >= GFX2_AOP_COUNT) {
        return false;
    }
    uint32_t uses = alu_uses[aop];
    bool immediate = GFX2_ALU_I(word) != 0;
    if ((uses & USES_IMM) && !immediate) {
        return false;
    }
    uint32_t used = ALU_AOP;
    used |= (uses & USES_RD) ? ALU_RD : 0;
    used |= (uses & USES_RA) ? ALU_RA : 0;
    if (uses & (USES_B | USES_IMM)) {
        used |= ALU_I | (immediate ? ALU_IMM : ALU_RB);
    }
    return (word & ~used) == 0 && GFX2_ALU_IMM(word) <= alu_immediate_max(aop);
}

/* The six extensions are legal only on a selector the corresponding slot uses. */
static bool extended_pair(Gfx2PpWord w)
{
    uint32_t fop = GFX2_FETCH_FOP(w.fetch);
    uint32_t op = GFX2_ALU_AOP(w.alu);
    uint32_t allowed = fop ? 0x400u : 0;
    if (fop == GFX2_FOP_TEX && GFX2_FETCH_CM(w.fetch) == GFX2_CM_REG) {
        allowed |= 0x300u;
    }
    if (op == GFX2_RESULT) {
        return !(w.alu & 0x038fffffu) && fetch_valid(w.fetch & ~(allowed | 0x40u));
    }
    if (!alu_valid(w.alu)) {
        return false;
    }
    uint32_t uses = alu_uses[op];
    allowed |= uses & USES_RD ? 0x80u : 0;
    allowed |= uses & USES_RA ? 0x40u : 0;
    allowed |= (uses & USES_B) && !GFX2_ALU_I(w.alu) ? 0x20u : 0;
    return fetch_valid(w.fetch & ~allowed);
}

/* One linear pass. Each body contributes once per iteration including ENDREP.
 * Two levels bound the maximum to 256 * 256 * 256 pairs before control overhead
 * is discounted. No unrolling and no partial state update on a rejected load. */
uint32_t gfx2_program_decode(Gfx2Cp *cp, uint32_t first, uint32_t count, bool compact)
{
    if (!count || count > (compact ? 256u : 16u) || first < GFX2_FREE_SLOT || first > PROGRAM_SLOT_LAST ||
        first + (count - 1) / GFX2_PROGRAM_WORDS_PER_SLOT > PROGRAM_SLOT_LAST) {
        return GFX2_DESCRIPTOR;
    }
    uint32_t depth = 0, lengths[3] = {0}, repeats[2] = {0};
    bool indexed = false, result = false;
    for (uint32_t i = 0; i < count; i++) {
        Gfx2PpWord w = gfx2_program_word(cp->set, first, i);
        uint32_t op = GFX2_ALU_AOP(w.alu);
        bool typed = GFX2_FETCH_FOP(w.fetch) == GFX2_FOP_TEX && GFX2_FETCH_M(w.fetch);
        if (!compact && (typed || (w.fetch & 0x7e0u) || op >= GFX2_REPEAT)) {
            return GFX2_DESCRIPTOR;
        }
        if (op == GFX2_REPEAT) {
            if (depth == 2 || w.fetch || (w.alu & 0x03ffff00u)) {
                return GFX2_DESCRIPTOR;
            }
            repeats[depth++] = (w.alu & 255u) + 1;
            lengths[depth] = 0;
        } else if (op == GFX2_ENDREP) {
            if (!depth || !lengths[depth] || w.fetch || (w.alu & 0x03ffffffu)) {
                return GFX2_DESCRIPTOR;
            }
            depth--;
            lengths[depth] += 1 + repeats[depth] * (lengths[depth + 1] + 1);
        } else {
            indexed |= op == GFX2_AOP_OUT || GFX2_FETCH_FOP(w.fetch) == GFX2_FOP_DST;
            result = op == GFX2_RESULT;
            if (!extended_pair(w) || (result && (depth || indexed || i + 1 != count))) {
                return GFX2_DESCRIPTOR;
            }
            lengths[depth]++;
        }
    }
    if (depth) {
        return GFX2_DESCRIPTOR;
    }
    cp->expanded = lengths[0];
    cp->numerical = result;
    return GFX2_VALID;
}

/* NOP, DST and every LIN fetch charge 1. AFF, and TEX with REG, charge 2. */
uint32_t gfx2_fetch_charge(uint32_t word)
{
    uint32_t fop = GFX2_FETCH_FOP(word);
    bool samples = fop == GFX2_FOP_TEX || fop == GFX2_FOP_TILE || fop == GFX2_FOP_SPR;
    return samples && GFX2_FETCH_CM(word) != GFX2_CM_LIN ? 2 : 1;
}

uint32_t gfx2_program_charge(const uint8_t *set, uint32_t first, uint32_t count)
{
    uint32_t charge = 1;
    for (uint32_t j = 0; j < count; j++) {
        uint32_t c = gfx2_fetch_charge(gfx2_program_word(set, first, j).fetch);
        charge = c > charge ? c : charge;
    }
    return charge;
}

/* A binding holding a valid input-TRAM surface of 4 bpp, or of 8 bpp too when eight is set. */
static bool texels_bound(const Gfx2Cp *cp, uint32_t binding, bool eight)
{
    Gfx2Surface surface;
    if (!gfx2_surface_read(cp->set, cp->surface[binding], &surface) ||
        surface.space != GFX2_SPACE_INPUT) {
        return false;
    }
    return surface.format == FORMAT_4BPP || (eight && surface.format == FORMAT_8BPP);
}

static bool map_bound(const Gfx2Cp *cp, uint32_t binding)
{
    Gfx2Surface surface;
    return gfx2_surface_read(cp->set, cp->surface[binding], &surface) &&
           surface.space == GFX2_SPACE_MAP;
}

static bool fetch_bound(const Gfx2Cp *cp, uint32_t word)
{
    uint32_t s = GFX2_FETCH_S(word);
    switch (GFX2_FETCH_FOP(word)) {
    case GFX2_FOP_TEX:
        if (GFX2_FETCH_M(word)) {
            Gfx2Surface surface;
            return gfx2_surface_read(cp->set, cp->surface[s], &surface) && surface.managed &&
                   surface.space == GFX2_SPACE_INPUT && surface.format == FORMAT_8BPP;
        }
        return texels_bound(cp, s, true);
    case GFX2_FOP_TILE:
        return texels_bound(cp, s, false) && map_bound(cp, GFX2_FETCH_M(word));
    case GFX2_FOP_SPR:
        return texels_bound(cp, s, false);
    default:
        return true;
    }
}

/* A REMAP names a table that RTAB has bound. Its immediate is 0 to 3 in a checked program. */
static bool alu_bound(const Gfx2Cp *cp, uint32_t word)
{
    return GFX2_ALU_AOP(word) != GFX2_AOP_REMAP || cp->remap[GFX2_ALU_IMM(word) & 3u] != 0;
}

uint32_t gfx2_program_bound(const Gfx2Cp *cp)
{
    if (cp->program.count == 0) {
        return GFX2_STATE;
    }
    for (uint32_t j = 0; j < cp->program.count; j++) {
        Gfx2PpWord word = gfx2_program_word(cp->set, cp->program.first, j);
        if (!fetch_bound(cp, word.fetch) || !alu_bound(cp, word.alu)) {
            return GFX2_STATE;
        }
    }
    return GFX2_VALID;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
