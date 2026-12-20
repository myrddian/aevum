/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_cp.h"

#include "gfx2_pp.h"

#include <stddef.h>

/* The dispatch group, opcodes 2x (command-list ISA v1, §Dispatch). BANDS and ENDB open and close
 * a band (gfx2_band.c). DRAW and DRAWD clip and charge in both walks (gfx2_draw.c), and run the
 * pixel processor over the clipped rectangle only while memory is attached (gfx2_pp_run.c). */

#define DRAWD_IMM_RESERVED UINT32_C(0xff00)

static uint64_t extent(const Gfx2Surface *s)
{
    return (uint64_t)s->base + (uint64_t)(s->height - 1) * s->stride + s->row_bytes;
}

/* A numerical band takes any number of DRAWs, each clipped in elements (ADR 0071). A managed
 * view overlapping a roleless target is TRANSFER. A display page never overlaps one. */
static uint32_t numerical_draw(Gfx2Cp *cp)
{
    Gfx2Surface dst, src;
    if (!gfx2_surface_read(cp->set, cp->band.target, &dst)) {
        return GFX2_STATE;
    }
    for (uint32_t i = 0; dst.role == GFX2_ROLE_NONE && i <= GFX2_SURFACE_BINDINGS; i++) {
        uint32_t slot = i < GFX2_SURFACE_BINDINGS ? cp->surface[i] : cp->rowtab.slot;
        if (gfx2_surface_read(cp->set, slot, &src) && src.managed &&
            src.base < extent(&dst) && dst.base < extent(&src)) {
            return GFX2_TRANSFER;
        }
    }
    cp->band.populated = true;
    return GFX2_VALID;
}

static uint32_t charge_draw(Gfx2Cp *cp, const Gfx2Rect *rect)
{
    uint64_t cost = gfx2_draw_cost(cp, rect);
    if (cp->expanded > cp->program.count && cost > GFX2_FRAME_COST_MAX) {
        return GFX2_COST;
    }
    gfx2_cp_charge(cp, cost, 0);
    return GFX2_VALID;
}

/* DRAW has no IMM operand. */
static uint32_t dispatch_draw(Gfx2Cp *cp, uint32_t header, const uint32_t *args)
{
    if (GFX2_IMM(header) != 0) {
        return GFX2_ENCODING;
    }
    Gfx2Rect rect;
    uint32_t code = gfx2_draw_rect(cp, args, &rect);
    if (code != GFX2_VALID) {
        return code;
    }
    if (cp->numerical) {
        code = numerical_draw(cp);
        if (code != GFX2_VALID) {
            return code;
        }
    }
    code = charge_draw(cp, &rect);
    if (code != GFX2_VALID) {
        return code;
    }
    if (cp->memory != NULL) {
        gfx2_pp_draw(cp, &rect);
    }
    return GFX2_VALID;
}

/* IMM holds the sprite slot in 7:0. An enabled sprite loads its uniforms after the charge, in
 * both walks, since they are CP state the next commands see (ruling D7). Its pixels run after
 * the load, so they see the sprite's uniforms, under any row-table override (ruling D11). */
static uint32_t dispatch_drawd(Gfx2Cp *cp, uint32_t header)
{
    uint32_t imm = GFX2_IMM(header);
    if (imm & DRAWD_IMM_RESERVED) {
        return GFX2_ENCODING;
    }
    Gfx2Rect rect;
    bool enabled;
    uint32_t code = gfx2_draw_sprite(cp, imm, &rect, &enabled);
    if (code != GFX2_VALID) {
        return code;
    }
    if (cp->numerical) {
        return GFX2_STATE;
    }
    code = charge_draw(cp, &rect);
    if (code != GFX2_VALID) {
        return code;
    }
    if (enabled) {
        gfx2_draw_sprite_load(cp, imm);
    }
    if (enabled && cp->memory != NULL) {
        gfx2_pp_draw(cp, &rect);
    }
    return GFX2_VALID;
}

/* ENDB has no operand. */
static uint32_t dispatch_endb(Gfx2Cp *cp, uint32_t header)
{
    if (GFX2_IMM(header) != 0) {
        return GFX2_ENCODING;
    }
    return gfx2_band_close(cp);
}

/* The table routes only the dispatch opcodes here. */
uint32_t gfx2_cp_dispatch(Gfx2Cp *cp, const uint8_t *state, uint32_t header, const uint32_t *args)
{
    switch (GFX2_OPCODE(header)) {
    case GFX2_OP_DRAW:
        return dispatch_draw(cp, header, args);
    case GFX2_OP_DRAWD:
        return dispatch_drawd(cp, header);
    case GFX2_OP_BANDS:
        return gfx2_band_open(cp, state, header, args[0]);
    case GFX2_OP_ENDB:
        return dispatch_endb(cp, header);
    default:
        return GFX2_ENCODING;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
