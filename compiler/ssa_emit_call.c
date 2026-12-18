/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "ssa_lower.h"

/* Slots are numbered bottom up. The temporaries under the call's inputs
 * are expression results still needed by the caller. Each live word gets
 * one private FP-relative home shared by the call sites of this function. */
static int homes(SsaEmit *e, const SsaStep *s, int count, uint32_t *offset)
{
    uint32_t mask = e->a->saved[s->op];
    int word = e->a->nframe;
    int i;

    if (e->open < 0 || (e->open < 32 && (mask >> e->open))) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        offset[i] = 0;
        if (i >= e->open || (mask & (1u << i))) {
            word++;
            offset[i] = 0u - e->frame - 4u * (uint32_t)word;
        }
    }
    return word <= e->a->nframe + e->a->save_words;
}

/* Carry one register argument through the pops. This handles a dying
 * argument without staging it, or reuses a live bottom word after saving
 * it. More complex layouts use the general register shuffle below. */
#define SHUFFLE_INPUTS (-2)
#define NO_CARRY (-1)

static int carry_input(const SsaEmit *e, const SsaStep *s, const uint32_t *offset)
{
    int keep = NO_CARRY;
    int reuse = NO_CARRY;
    int i;

    for (i = 0; i < s->nuses; i++) {
        const SsaUse *u = &s->uses[i];

        if (u->src == SSA_SRC_STACK) {
            return SHUFFLE_INPUTS;
        }
        if (u->src == SSA_SRC_SLOT) {
            int pos = e->a->where[u->value];

            if (pos < 0 || pos >= e->open) {
                return SHUFFLE_INPUTS;
            }
            if (!offset[pos]) {
                if (keep != NO_CARRY) {
                    return SHUFFLE_INPUTS;
                }
                keep = i;
            } else if (!pos) {
                reuse = i;
            }
        }
    }
    return keep == NO_CARRY ? reuse : keep;
}

static void pick(SsaEmit *e, int depth)
{
    if (depth > STACK_LOCALS_NEAR) {
        e->far = 1;
    } else if (depth <= 1) {
        ssa_emit(e, depth ? OP_OVER : OP_DUP, 0);
    } else {
        ssa_emit(e, OP_PICK, (uint32_t)depth);
    }
}

/* Slide inputs down over the caller's old positions without staging them
 * in RAM. Copy the overlapping portion from the bottom up, then consume
 * the disjoint suffix from the top. CALLI's target is the final input. */
static void compact(SsaEmit *e, int count, int inputs)
{
    int i;

    if (!count) {
        return;
    }
    if (count + inputs > STACK_LOCALS_NEAR) {
        e->far = 1;
        return;
    }
    for (i = 0; i < inputs - count; i++) {
        pick(e, inputs - 1 - i);
        ssa_emit(e, OP_PUT, (uint32_t)(count + inputs - i));
    }
    for (i = 0; i < count; i++) {
        if (i < inputs) {
            ssa_emit(e, OP_PUT, (uint32_t)count);
        } else {
            ssa_emit(e, OP_DROP, 0);
        }
    }
}

static void save_inputs(SsaEmit *e, const SsaStep *s, const uint32_t *offset, int count, int carry)
{
    int keep = carry < 0 ? -1 : e->a->where[s->uses[carry].value];
    int stacked = ssa_sched_stacked(s);
    int i;

    for (i = count - 1; i >= 0; i--) {
        if (i < keep) {
            ssa_emit(e, OP_SWAP, 0);
        }
        if (offset[i]) {
            if (carry == SHUFFLE_INPUTS) {
                pick(e, count + stacked - 1 - i);
            } else if (i == keep) {
                ssa_emit(e, OP_DUP, 0);
            }
            ssa_emit(e, OP_STL, offset[i]);
        } else if (carry != SHUFFLE_INPUTS && i != keep) {
            ssa_emit(e, OP_DROP, 0);
        }
    }
    for (i = stacked; i < s->nuses; i++) {
        const SsaUse *u = &s->uses[i];

        if (i == carry) {
            e->t++;
        } else if (carry != SHUFFLE_INPUTS && u->src == SSA_SRC_SLOT) {
            ssa_emit(e, OP_LDL, offset[e->a->where[u->value]]);
            e->t++;
        } else {
            ssa_emit_source(e, u->value, u->src);
        }
        if (i < carry) {
            ssa_emit(e, OP_SWAP, 0);
        }
    }
    if (carry == SHUFFLE_INPUTS) {
        compact(e, count, s->nuses);
    }
}

void ssa_emit_call(SsaEmit *e, const SsaStep *s)
{
    const SsaOp *op = &e->f->ops[s->op];
    uint32_t offset[ABI_WORDS];
    int count = e->open + e->t - ssa_sched_stacked(s);
    int result = op->nres;
    int i;

    if (count < e->open || count > STACK_LOCALS_NEAR || !homes(e, s, count, offset)) {
        e->fault = 1;
        return;
    }
    save_inputs(e, s, offset, count, carry_input(e, s, offset));
    *ssa_emit_next(e) = ssa_emit_insn(e->f, op);
    e->t += op->nres - op->nargs;
    if (s->result == SSA_RES_DROP) {
        ssa_emit_result(e, op->id, s->result);
        result = 0;
    }
    /* The result temporarily occupies position zero. Load that position
     * last and exchange once. Reopen dead positions without reading RAM. */
    for (i = result; i < count; i++) {
        ssa_emit(e, offset[i] ? OP_LDL : OP_LIT, offset[i]);
    }
    if (result && count) {
        ssa_emit(e, offset[0] ? OP_LDL : OP_LIT, offset[0]);
        if (count == 1) {
            ssa_emit(e, OP_SWAP, 0);
        } else {
            ssa_emit(e, OP_XCH, (uint32_t)count);
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
