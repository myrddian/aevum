/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "pixel.h"

static bool surface(CoreView view, uint32_t s)
{
    uint32_t slot = gc_surface(view, 0);
    uint32_t word = 0x10000000u | (slot << 8) | s;
    return slot && gc_replay(&word, 1, 4);
}

/* ROWTAB latches the slot. S0 is available again for the program immediately. */
static bool rows(const GcBinding *b)
{
    uint32_t words[2] = {0x14010100u, b->first | ((b->count - 1) << 8)};
    return surface(b->rows, 0) && gc_replay(words, 2, 2);
}

static bool uniforms(const GcBinding *b, GcSceneInputs *inputs, bool sprite)
{
    uint32_t mask = b->program->uniforms;
    if (sprite) {
        /* DRAWD supplies the matrix and four sprite words. */
        mask &= ~0x0f3c0000u;
    }
    for (uint32_t i = 0; i < 28 && mask; i++, mask >>= 1) {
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
        if (!slot || !gc_replay(words, 2, 1 + n)) {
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
    for (uint32_t i = 0; i < 8; i++) {
        if (p->samples[i]) {
            CoreView v = inputs && i < 3 ? inputs->surfaces[i] : b->surfaces[i];
            if (!surface(v, i)) {
                return false;
            }
        }
    }
    for (uint32_t i = 0; i < 4; i++) {
        if (p->tables & (1u << i)) {
            uint32_t table = gc_constant(b->remap[i], 64);
            uint32_t bind = 0x15000000u | (i << 8) | table;
            if (!table || !gc_replay(&bind, 1, 2)) {
                return false;
            }
        }
    }
    uint32_t slot = gc_constant(p->words, 2 * p->pairs);
    uint32_t program = 0x11000000u | ((p->pairs - 1) << 8) | slot;
    return slot && gc_replay(&program, 1, 1) && uniforms(b, inputs, sprite);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
