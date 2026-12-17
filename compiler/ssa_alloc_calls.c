/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "ssa_lower.h"
#include "value_guides.h"

#include <string.h>

/* The most temporaries on the stack at any point of the function: an operation's peak, or an exit
 * copy's, which moves one word at a time over the temporaries there. */
static int peak_temps(const SsaFunc *f, const SsaAlloc *a, const SsaGraph *g)
{
    int peak = 0;
    int k;
    int i;

    for (k = 0; k < f->nrpo; k++) {
        const SsaBlock *block = &f->blocks[f->rpo[k]];

        if (block->nsuccs > 0 && a->exit_temps[f->rpo[k]] + 1 > peak) {
            peak = a->exit_temps[f->rpo[k]] + 1;
        }
        for (i = 0; i < block->nops; i++) {
            if (g->peak[block->ops[i]] > peak) {
                peak = g->peak[block->ops[i]];
            }
        }
    }
    return peak;
}

int ssa_alloc_budget(const SsaFunc *f, const SsaAlloc *a, const SsaGraph *g)
{
    int budget = VALUE_STACK_ENTRIES - VALUE_SSA_ENTRY_DEPTH - peak_temps(f, a, g);

    if (budget > SSA_REG_CAP) {
        budget = SSA_REG_CAP;
    }
    if (budget > SSA_SLOTS_MAX) {
        budget = SSA_SLOTS_MAX;
    }
    return budget < f->arg_words ? f->arg_words : budget;
}

/* Every live word crossing a v7 call costs a store and a load, independently of
 * what the callee does. Keep this charge separate from the final code comparison. */
void ssa_alloc_call_charges(const SsaFunc *f, const SsaGraph *g, int32_t *charge)
{
    int words = f->live->words;
    int k;
    int c;

    memset(charge, 0, sizeof *charge * (size_t)(g->n + 1));
    for (k = 0; k < g->ncalls; k++) {
        int block = f->ops[g->call[k]].block;
        int32_t spill = (GUIDE_LOAD + GUIDE_STORE) * (int32_t)ssa_block_weight(f, block);
        const uint32_t *across = g->across + (size_t)k * (size_t)words;

        for (c = 0; c < g->n; c++) {
            int v = g->value[c];

            if ((across[v >> 5] >> (v & 31)) & 1u) {
                charge[c] = guide_add(charge[c], spill);
            }
        }
    }
}

/* Project live SSA values onto their final register positions. A frame
 * home is already safe. Temporaries under a call are also live, unlike
 * temporaries consumed by the call as arguments or the CALLI target. */
int ssa_plan_calls(SsaFunc *f, SsaAlloc *a, const SsaGraph *g)
{
    int k;

    if (!g->ncalls) {
        return 1;
    }
    if (a->nslots > 32) {
        return 0;
    }
    a->saved = arena_alloc(&f->arena, sizeof *a->saved * (size_t)f->nops);
    for (k = 0; k < g->ncalls; k++) {
        int id = g->call[k];
        const SsaStep *s = ssa_sched_find(f, a, id);
        const uint32_t *row = g->across + (size_t)k * (size_t)f->live->words;
        int words;
        int i;

        if (s == NULL) {
            return 0;
        }
        words = ssa_sched_under(a, s);
        if (words < 0) {
            return 0;
        }
        for (i = 0; i < g->n; i++) {
            int v = g->value[i];

            if (a->home[v] == SSA_HOME_SLOT && ((row[v >> 5] >> (v & 31)) & 1u)) {
                if (a->where[v] < 0 || a->where[v] >= a->nslots) {
                    return 0;
                }
                a->saved[id] |= 1u << a->where[v];
                words++;
            }
        }
        if (words > a->save_words) {
            a->save_words = words;
        }
    }
    return 1;
}

int ssa_alloc_frame_ops(const SsaFunc *f)
{
    int k;
    int i;

    for (k = 0; k < f->nrpo; k++) {
        const SsaBlock *block = &f->blocks[f->rpo[k]];

        for (i = 0; i < block->nops; i++) {
            int code = f->ops[block->ops[i]].code;

            if (code == OP_LDL || code == OP_STL || code == OP_LEAL) {
                return 1;
            }
        }
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
