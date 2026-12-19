/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_cp.h"

#include <string.h>

/* ROWTAB and RTAB (§Commands, State; rulings D5 and D6). Both only latch bindings in the CP
 * state. Every check reads the list and descriptor words and the CP state, never device memory
 * (ruling T13), so the pre-pass and the frame agree. */

#define ROWTAB_IMM_RESERVED UINT32_C(0xfef8)
#define ROWTAB_ENABLE UINT32_C(0x100)
#define ROWTAB_ARG_RESERVED UINT32_C(0xfffff8e0)
#define ROWTAB_WORD_BYTES 4
#define RTAB_IMM_RESERVED UINT32_C(0xfc00)
#define RTAB_SLOT_LAST UINT32_C(255)
#define RTAB_SLOTS 4
#define COST_TABLE 2
#define UNIFORM_SETTABLE 28 /* U0-U27 are writable. */

/* With the table enabled, the binding must hold an input-TRAM surface whose rows hold the k
 * words. The slot is latched, so a later SURF of the binding does not move the table. */
static uint32_t rowtab_resolve(const Gfx2Cp *cp, uint32_t binding, uint32_t count, uint32_t *slot)
{
    Gfx2Surface surface;
    *slot = cp->surface[binding];
    if (!gfx2_surface_read(cp->set, *slot, &surface) || surface.space != GFX2_SPACE_INPUT ||
        surface.row_bytes < ROWTAB_WORD_BYTES * count) {
        return GFX2_STATE;
    }
    return GFX2_VALID;
}

/* IMM holds the binding in 2:0 and the enable in 8. The argument holds the first uniform in 4:0
 * and the words per row - 1 in 10:8, which must stay within U0-U27. */
uint32_t gfx2_cp_rowtab(Gfx2Cp *cp, uint32_t header, uint32_t argument)
{
    uint32_t imm = GFX2_IMM(header);
    uint32_t first = argument & 0x1fu;
    uint32_t count = ((argument >> 8) & 7u) + 1;
    if ((imm & ROWTAB_IMM_RESERVED) || (argument & ROWTAB_ARG_RESERVED) ||
        first + count > UNIFORM_SETTABLE) {
        return GFX2_ENCODING;
    }
    Gfx2RowTable table = {0, 0, 0, false};
    if (imm & ROWTAB_ENABLE) {
        uint32_t code = rowtab_resolve(cp, imm & 7u, count, &table.slot);
        if (code != GFX2_VALID) {
            return code;
        }
        table.first = first;
        table.count = count;
        table.enabled = true;
    }
    gfx2_cp_charge(cp, COST_TABLE, 0);
    cp->rowtab = table;
    return GFX2_VALID;
}

/* IMM holds the first slot in 7:0 and the table in 9:8. The four slots must lie in 32-255. */
uint32_t gfx2_cp_rtab(Gfx2Cp *cp, uint32_t header)
{
    uint32_t imm = GFX2_IMM(header);
    if (imm & RTAB_IMM_RESERVED) {
        return GFX2_ENCODING;
    }
    uint32_t first = imm & 0xffu;
    if (first < GFX2_FREE_SLOT || first + RTAB_SLOTS - 1 > RTAB_SLOT_LAST) {
        return GFX2_DESCRIPTOR;
    }
    gfx2_cp_charge(cp, COST_TABLE, 0);
    cp->remap[(imm >> 8) & 3u] = first;
    return GFX2_VALID;
}

static void stage(uint8_t *state, const uint8_t *src, uint32_t offset, uint32_t bytes)
{
    uint8_t *staged = state + GFX2_STAGED_OFFSET;
    if (!gfx2_word(state, GFX2_PALETTE_PENDING) && bytes < 1024) {
        memcpy(staged, state + CONS32_PALETTE_OFFSET, 1024);
    }
    for (uint32_t i = 0; i < bytes; i += 4) {
        le_write(staged + offset + i, le_read(src + i) & 0xffffffu);
    }
    gfx2_word_write(state, GFX2_PALETTE_PENDING, 1);
}

uint32_t gfx2_cp_lookup(Gfx2Cp *cp, const uint8_t *state, uint32_t header)
{
    uint32_t imm = GFX2_IMM(header);
    bool palette = GFX2_OPCODE(header) == GFX2_OP_VPAL;
    bool partial = palette && (imm & 4096);
    uint32_t bytes = !palette ? 256 : partial ? 64 : 1024;
    uint32_t bank = (imm >> 8) & 15;
    Gfx2Surface s;
    if (imm & ~(partial ? 0x1f1fu : palette ? 0x1fu : 0x31fu)) {
        return GFX2_ENCODING;
    }
    if (!gfx2_surface_read(cp->set, imm & 31, &s) || s.format != 3) {
        return GFX2_DESCRIPTOR;
    }
    if (s.space != GFX2_SPACE_VRAM || s.role || (s.base & 3)) {
        return GFX2_TRANSFER;
    }
    if (s.width < bytes) {
        return GFX2_BOUNDS;
    }
    for (uint32_t i = 0; i < 2 && (gfx2_slot_word(cp->set, 0, 5) & GFX2_RASTER_VALID); i++) {
        uint32_t page = gfx2_slot_word(cp->set, 0, i);
        if (s.base < page + gfx2_raster_page_bytes(state) && page < s.base + bytes) {
            return GFX2_TRANSFER;
        }
    }
    gfx2_cp_charge(cp, 1 + bytes / 4, bytes);
    if (!palette) {
        cp->remap[bank] = 256;
    }
    if (cp->memory) {
        const uint8_t *src = cp->memory + gfx2_offset_vram(cp->memory) + s.base;
        if (palette) {
            stage(cp->memory, src, bank * 64, bytes);
        } else {
            memcpy(cp->memory + GFX2_REMAP_OFFSET + bank * 256, src, bytes);
        }
    }
    return GFX2_VALID;
}
