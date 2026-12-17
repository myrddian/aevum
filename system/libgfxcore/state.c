/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "pixel.h"
#include "storage.h"
#include <cons32_g2_driver.h>

Cons32DeviceStatus core_palette_load(CoreFrame *frame, CoreView source, uint32_t bank)
{
    CoreSurface s;
    uint32_t bytes = bank == CORE_PALETTE_ALL ? 1024 : 64;
    if (!gc_frame(frame) || gc_in_bands() || bank > CORE_PALETTE_ALL || !gc_view(source, &s) ||
        s.space != CORE_VRAM || s.bpp != 8 || s.role || (s.offset & 3) || s.width < bytes) {
        return CONS32_DEVICE_INVALID;
    }
    Cons32DeviceStatus status = g2_driver_pp_check(4);
    if (status != CONS32_DEVICE_OK) {
        return gc_result(status);
    }
    GcMark mark;
    gc_mark(&mark);
    uint32_t slot = gc_surface(source, 0);
    uint32_t select = bank == CORE_PALETTE_ALL ? 0 : 4096 | (bank << 8);
    uint32_t word = 0x17000000u | select | slot;
    if (!slot || !gc_words(&word, 1) || !gc_charge(1, 1 + bytes / 4, bytes)) {
        gc_rollback(&mark);
        return CONS32_DEVICE_NO_SPACE;
    }
    return CONS32_DEVICE_OK;
}

static bool surface(CoreView view, uint32_t s)
{
    uint32_t slot = gc_surface(view, 0);
    uint32_t word = 0x10000000u | (slot << 8) | s;
    if (!slot || !gc_replay(&word, 1, 4, 0)) {
        return false;
    }
    gc_state.draft.bound[s] = (uint8_t)slot;
    return true;
}

/* Views are range-checked on creation. Include the padding between rows
 * in the interval, just as the CP does when validating a numerical draw. */
static uint32_t end_byte(const CoreSurface *s)
{
    return s->offset + (s->height - 1) * s->stride + (s->width * s->bpp + 7) / 8;
}

static bool overlaps(CoreView target, CoreView source)
{
    if (!source || gc_resource(target) != gc_resource(source)) {
        return false;
    }
    CoreSurface dst, src;
    return gc_view(target, &dst) && gc_view(source, &src) && (src.flags & CORE_MANAGED) &&
           dst.offset < end_byte(&src) && src.offset < end_byte(&dst);
}

bool gc_disjoint(const GcBinding *b, CoreView target)
{
    if (overlaps(target, b->rows)) {
        return false;
    }
    for (uint32_t i = 0; i < b->program->sample_end; i++) {
        if (b->program->samples[i] && overlaps(target, b->surfaces[i])) {
            return false;
        }
    }
    return true;
}

/* The CP checks every bound input, even slots unused by this program.
 * Withdraw an earlier managed alias by binding the ordinary VRAM view.
 * ROWTAB replaces S0 itself and the new program binds every used slot. */
bool gc_clear_aliases(const GcBinding *b, CoreView target)
{
    for (uint32_t i = b->rows ? 1 : 0; i < 8; i++) {
        uint32_t slot = gc_state.draft.bound[i];
        if (slot && !b->program->samples[i] && overlaps(target, gc_state.surface[slot]) &&
            !surface(target, i)) {
            return false;
        }
    }
    return true;
}

/* ROWTAB latches the slot. S0 is available again for the program immediately. */
static bool rows(const GcBinding *b)
{
    uint32_t words[2] = {0x14010100u, b->first | ((b->count - 1) << 8)};
    return surface(b->rows, 0) && gc_replay(words, 2, 2, 0);
}

static bool uniforms(const GcBinding *b, GcSceneInputs *inputs, bool sprite)
{
    uint32_t mask = b->program->uniforms;
    if (sprite) {
        /* DRAWD supplies the matrix and four sprite words. */
        mask &= ~0x0f3c0000u;
    }
    /* TILE and SPR generally use only the implicit uniforms at U16 and above. */
    uint32_t first = (mask & 0xffffu) ? 0 : 16;
    mask >>= first;
    for (uint32_t i = first; i < 28 && mask; i++, mask >>= 1) {
        if (!(mask & 1u)) {
            continue;
        }
        uint32_t values[16];
        uint32_t n = 0;
        while (n < 16 && (mask & (1u << n))) {
            uint32_t u = i + n;
            values[n] = b->uniform[u];
            if (inputs && (u == 16 || u == 17)) {
                values[n] = u == 16 ? inputs->scroll : inputs->layer;
            }
            n++;
        }
        uint32_t slot = gc_slot(values, n);
        if (inputs && i == 16) {
            inputs->slot = slot;
        }
        uint32_t words[2] = {0x13010000u | slot, i | ((n - 1) << 8)};
        if (!slot || !gc_replay(words, 2, 1 + n, 0)) {
            return false;
        }
        i += n - 1;
        mask >>= n - 1;
    }
    return true;
}

bool gc_emit_state(const GcBinding *b, GcSceneInputs *inputs, bool sprite)
{
    const GcProgram *p = b->program;
    if (b->rows && !rows(b)) {
        return false;
    }
    for (uint32_t i = 0; i < p->sample_end; i++) {
        if (p->samples[i]) {
            CoreView v = inputs && i < 3 ? inputs->surfaces[i] : b->surfaces[i];
            if (!surface(v, i)) {
                return false;
            }
        }
    }
    for (uint32_t i = 0, mask = p->tables; mask; i++, mask >>= 1) {
        if (mask & 1u) {
            CoreView src = b->lookup[i];
            uint32_t table = src ? gc_surface(src, 0) : gc_constant(b->remap[i], 64);
            uint32_t bind = (src ? 0x16000000u : 0x15000000u) | (i << 8) | table;
            if (!table || !gc_replay(&bind, 1, src ? 65 : 2, src ? 256 : 0)) {
                return false;
            }
        }
    }
    uint32_t slot = gc_constant(p->words, 2 * p->pairs);
    uint32_t program = 0x11000000u | ((p->pairs - 1) << 8) | slot;
    return slot && gc_replay(&program, 1, 1, 0) && uniforms(b, inputs, sprite);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
