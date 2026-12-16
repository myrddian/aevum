/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gen.h"
#include "stack_locals.h"

#include <stdlib.h>
#include <string.h>

/* A call elsewhere in the function prevents whole-function register allocation.
 * Carry only the locals used by a closed, call-free loop. The incoming and outgoing
 * depth is zero, so no promoted value reaches a caller save or a callee. */
typedef struct RegisterLoop {
    int first;
    int exit;
    int room;
    int count;
    int32_t slot[STACK_LOCALS_MAX];
    int written[STACK_LOCALS_MAX];
} RegisterLoop;

static int branch(const Insn *in)
{
    return in->op == OP_JMP || in->op == OP_JZ;
}

/* No indirect entries or stack observers. The operand walk already proved reachable
 * joins, but check every reference before following it, including unreachable code. */
static int direct_flow(const StackFunction *f)
{
    int i;

    for (i = f->begin + 1; i < f->end; i++) {
        const Insn *in = &f->image->code[i];

        if (in->op == OP_JMPI || in->op == OP_WORD || in->op == OP_RDCTX ||
            in->op == OP_WRCTX || in->op == OP_STACKROOM || in->op == OP_IRET ||
            in->op == OP_EI_RET || in->fixed) {
            return 0;
        }
        if (branch(in) && (in->kind != OPND_REF || in->imm || in->ref < 0 ||
                           in->ref >= f->image->sym_count || f->labels[in->ref] <= f->begin ||
                           f->labels[in->ref] >= f->end)) {
            return 0;
        }
    }
    return 1;
}

/* Require the only entry to fall through the preheader, and all outgoing edges to
 * use the same exit label. No outside jump may land on the write-back sequence. */
static int closed_loop(const StackFunction *f, RegisterLoop *loop)
{
    int i;

    if (f->depth[loop->first - f->begin] != 0 || f->depth[loop->exit - f->begin] != 0) {
        return 0;
    }
    loop->room = STACK_LOCALS_MAX;
    for (i = f->begin + 1; i < f->end; i++) {
        const Insn *in = &f->image->code[i];
        int inside = i >= loop->first && i < loop->exit;
        int depth = f->depth[i - f->begin];

        if (branch(in)) {
            int to = f->labels[in->ref];

            if (inside != (to >= loop->first && to <= loop->exit)) {
                return 0;
            }
            if (inside && to <= i && i != loop->exit - 1) {
                return 0;
            }
        }
        if (!inside) {
            continue;
        }
        if (depth < 0 || in->op == OP_CALL || in->op == OP_CALLI || in->op == OP_SAVE ||
            in->op == OP_RESTORE || in->op == OP_LEAVE || in->op == OP_RET ||
            in->op == OP_HALT || in->op == OP_ENTER) {
            return 0;
        }
        if (loop->room > STACK_LOCALS_NEAR + 1 - depth) {
            loop->room = STACK_LOCALS_NEAR + 1 - depth;
        }
    }
    return loop->room > 0;
}

static void enqueue(const StackFunction *f, int *queue, int *tail, int at)
{
    if (at < f->end && !f->loop[at - f->begin]) {
        f->loop[at - f->begin] = 1;
        queue[(*tail)++] = at;
    }
}

/* Stop each path at its first definition. Reaching the header without one would
 * introduce a speculative read of an uninitialised frame slot, even on zero trips. */
static int initialized(const StackFunction *f, int first, int32_t offset, int *queue)
{
    int head = 0;
    int tail = 0;

    memset(f->loop, 0, (size_t)(f->end - f->begin) * sizeof *f->loop);
    enqueue(f, queue, &tail, f->begin + 1);
    while (head < tail) {
        int i = queue[head++];
        const Insn *in = &f->image->code[i];

        if (i == first) {
            return 0;
        }
        if (in->op == OP_STL && in->imm == (uint32_t)offset) {
            continue;
        }
        if (branch(in)) {
            enqueue(f, queue, &tail, f->labels[in->ref]);
        }
        if (in->op != OP_JMP && in->op != OP_RET && in->op != OP_HALT) {
            enqueue(f, queue, &tail, i + 1);
        }
    }
    return 1;
}

static void consider(const StackFunction *f, RegisterLoop *loop, int32_t offset, int *queue)
{
    int reads = 0;
    int writes = 0;
    int i;

    for (i = f->begin + 1; i < f->end; i++) {
        const Insn *in = &f->image->code[i];
        int use = stack_locals_access(in, offset);

        if (use < 0 || (use && in->kind != OPND_IMM)) {
            return;
        }
        if (use && i >= loop->first && i < loop->exit) {
            reads += in->op == OP_LDL;
            writes += in->op == OP_STL;
        }
    }
    if (reads && initialized(f, loop->first, offset, queue)) {
        loop->written[loop->count] = writes;
        loop->slot[loop->count++] = offset;
    }
}

static Insn op(Op opcode, uint32_t operand)
{
    Insn in = {0};

    in.op = opcode;
    in.kind = opcode == OP_DROP ? OPND_NONE : OPND_IMM;
    in.imm = operand;
    in.ref = -1;
    return in;
}

static int rewrite(const StackFunction *f, const RegisterLoop *loop, Insn *out)
{
    int n = 0;
    int i;
    int k;

    for (k = 0; k < loop->count; k++) {
        out[n++] = op(OP_LDL, (uint32_t)loop->slot[k]);
    }
    for (i = loop->first; i <= loop->exit; i++) {
        Insn in = f->image->code[i];

        if (in.op == OP_LDL || in.op == OP_STL) {
            for (k = 0; k < loop->count; k++) {
                if (in.imm == (uint32_t)loop->slot[k]) {
                    int depth = f->depth[i - f->begin] + loop->count - k - 1;

                    in = op(in.op == OP_LDL ? OP_PICK : OP_PUT, (uint32_t)depth);
                    break;
                }
            }
        }
        out[n++] = in;
    }
    for (k = loop->count - 1; k >= 0; k--) {
        out[n++] = loop->written[k] ? op(OP_STL, (uint32_t)loop->slot[k]) : op(OP_DROP, 0);
    }
    return n;
}

int gen_loop_registers(Gen *g, StackFunction *f)
{
    const Insn *code = f->image->code;
    int length = f->end - f->begin;
    int start = f->begin;
    int *queue;
    Insn *out = NULL;
    int capacity = 0;
    int n = 0;
    int i;

    if (!g->stack_locals || g->loop_stack || g->fn->is_interrupt || g->fn->type->is_variadic ||
        code[start].op != OP_ENTER || !direct_flow(f)) {
        return 0;
    }
    queue = malloc((size_t)length * sizeof *queue);
    if (queue == NULL) {
        abort();
    }
    for (i = start + 1; i + 1 < f->end; i++) {
        RegisterLoop loop = {0};
        const Obj *local;

        if (code[i].op != OP_JMP || code[i + 1].op != OP_LABEL) {
            continue;
        }
        loop.first = f->labels[code[i].ref];
        loop.exit = i + 1;
        if (loop.first < start || loop.first >= i || !closed_loop(f, &loop)) {
            continue;
        }
        for (local = g->fn->locals; local && loop.count < loop.room; local = local->next) {
            if (local->is_local && gen_is_word_local(local) && type_is_integer(local->type)) {
                consider(f, &loop, gen_slot(g, local), queue);
            }
        }
        if (loop.count) {
            out = gen_grow(out, &capacity, n + f->end - start + 2 * loop.count, sizeof *out);
            while (start < loop.first) {
                if (f->depth[start - f->begin] != -2) {
                    out[n++] = code[start];
                }
                start++;
            }
            n += rewrite(f, &loop, out + n);
            start = loop.exit + 1;
        }
    }
    free(queue);
    if (!out) {
        return 0;
    }
    while (start < f->end) {
        if (f->depth[start - f->begin] != -2) {
            out[n++] = code[start];
        }
        start++;
    }
    gen_set_tail(g, f->begin, out, n);
    f->end = g->im->count;
    free(out);
    return 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
