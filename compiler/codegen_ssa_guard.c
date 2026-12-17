/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gen.h"
#include "native_pack.h"
#include "value_guides.h"

#include <stdlib.h>
#include <string.h>

/* Each candidate gets a private symbol table for labels and loop alignment. */
void gen_guard_normal(Gen *g, Image *candidate, const Insn *raw, int count, int marker)
{
    Image *saved = g->im;

    candidate->syms = gen_grow(NULL, &candidate->sym_cap, saved->sym_count, sizeof *saved->syms);
    candidate->sym_count = saved->sym_count;
    memcpy(candidate->syms, saved->syms, (size_t)saved->sym_count * sizeof *saved->syms);
    g->im = candidate;
    gen_set_tail(g, 0, raw, count);
    if (!gen_stack_locals(g, 0, marker) && g->frameless_leaves) {
        gen_omit_leaf_frame(g, 0);
    }
    /* Include the existing loop register pass in the comparison. */
    gen_finish_operands(g, 0);
    g->im = saved;
}

/* Approximate dispatch costs from the opcode groups in the SSA study. Dynamic block moves,
 * calls and divisions use their fixed dispatch cost here; neither candidate changes their
 * payload. A symbolic literal always needs room for a relocation before placement. */
static int clocks(const Insn *in)
{
    uint8_t extension;

    switch (in->op) {
    case OP_LABEL: case OP_WORD: return 0;
    case OP_LIT:
        return in->kind == OPND_IMM && packed_short(OP_LIT, in->imm, 0, &extension)
                   ? ssa_cost_lit_short : ssa_cost_lit_long;
    case OP_SAVE: return (int)in->imm * GUIDE_SAVE_PAIR;
    case OP_RESTORE: return 0;
    case OP_ENTER: return 13;
    case OP_LEAVE: return 9;
    case OP_CALL: case OP_CALLI: return 8;
    case OP_RET: return 6;
    case OP_LDL: case OP_LOAD: case OP_LOADB: case OP_LOADBS:
    case OP_LOADH: case OP_LOADHS: return GUIDE_LOAD;
    case OP_JMP: return 4;
    case OP_STL: case OP_STORE: case OP_STOREB: case OP_STOREH: return GUIDE_STORE;
    case OP_JZ: case OP_LT: case OP_GT: case OP_LE: case OP_ULT: return 3;
    default: return 1;
    }
}

/* An exit test in a validation loop usually succeeds. Discounting every
 * subsequent block hides real save traffic at the end of a valid iteration.
 * Use the same per-loop weights as the allocator until profiles are available. */
static uint32_t score(Image *im)
{
    SsaFunc f;
    uint32_t total = 0;
    int k;

    if (!ssa_cfg_build(&f, im, 0, im->count)) {
        ssa_func_free(&f);
        return 0;
    }
    ssa_dom_compute(&f);
    ssa_loops_find(&f);
    for (k = 0; k < f.nrpo; k++) {
        int b = f.rpo[k];
        uint32_t weight = ssa_block_weight(&f, b);
        int i;

        for (i = f.blocks[b].first; i < f.blocks[b].end; i++) {
            const Insn *in = &im->code[i];
            uint32_t clocks_here = weight * (uint32_t)clocks(in);

            total = clocks_here > 0xffffffffu - total ? 0xffffffffu : total + clocks_here;
        }
    }
    ssa_func_free(&f);
    return total;
}

static uint32_t price(Gen *g, const Image *im, int begin)
{
    uint32_t cost;
    Image *saved = g->im;
    Image slice = *im;

    slice.count -= begin;
    slice.code = malloc((size_t)(slice.count + 1) * sizeof *slice.code);
    if (slice.code == NULL) {
        abort();
    }
    slice.code++;
    memcpy(slice.code, im->code + begin, (size_t)slice.count * sizeof *slice.code);
    peephole(&slice, NULL);
    /* Give a frameless function a dummy entry for the operand walk. */
    slice.code--;
    slice.count++;
    memset(slice.code, 0, sizeof *slice.code);
    g->im = &slice;
    cost = gen_check_operands(g, 1, 1);
    g->im = saved;
    slice.code++;
    slice.count--;
    if (cost) {
        cost = score(&slice);
    }
    free(slice.code - 1);
    return cost;
}

int gen_guard_choose(Gen *g, Image *normal, int enter)
{
    Image *im = g->im;
    uint32_t old = price(g, normal, 0);
    uint32_t ssa = price(g, im, enter);
    uint32_t margin = old / 1000u * 15u + old % 1000u * 15u / 1000u;

    /* Prefer SSA within the existing 1.5 percent matching band. */
    if (!old || old >= ssa || ssa - old <= margin) {
        return 0;
    }
    gen_set_tail(g, enter, normal->code, normal->count);
    free(im->syms);
    im->syms = normal->syms;
    im->sym_count = normal->sym_count;
    im->sym_cap = normal->sym_cap;
    normal->syms = NULL;
    return 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
