/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gen.h"

#include <stdlib.h>

/* Calls, the callee's argument prologue and the variadic operations
 * (spec/abi/c-calling-v1.md#calls and #variadic-functions). */

static Obj *direct_callee(const Node *n)
{
    const Node *f = n->lhs;

    if (f->kind == ND_ADDR && f->lhs->kind == ND_VAR && f->lhs->obj->is_function) {
        return f->lhs->obj;
    }
    return NULL;
}

/* The register ABI leaves room for temporaries while evaluating later arguments. A variadic
 * signature or a larger list receives one pointer to a private copy in the caller's frame.
 * The hidden result pointer, when present, precedes either representation. */
#define REGISTER_ARGS 16

static uint32_t arg_bytes(const Type *type)
{
    return type_is_record(type) ? ((uint32_t)type->size + 3u) & ~3u : 4u;
}

int gen_arg_block(const Type *ft)
{
    const Param *p;
    uint32_t bytes = 0;

    for (p = ft->params; p != NULL; p = p->next) {
        bytes += arg_bytes(p->type);
        if (bytes > 4u * REGISTER_ARGS) {
            return 1;
        }
    }
    return ft->is_variadic;
}

static int gen_args(Gen *g, Node *n)
{
    Node *arg;
    uint32_t bytes = 0;
    uint32_t slot;
    uint32_t offset;

    for (arg = n->args; arg != NULL; arg = arg->next) {
        uint32_t size = arg_bytes(arg->type);

        if (size > IMAGE_LIMIT - bytes) {
            gen_internal_error(n, "argument list larger than RAM");
            return 0;
        }
        bytes += size;
    }
    if (!n->func_type->is_variadic && bytes <= 4u * REGISTER_ARGS) {
        for (arg = n->args; arg != NULL; arg = arg->next) {
            if (type_is_record(arg->type)) {
                gen_push_record(g, arg);
            } else {
                gen_expr(g, arg);
            }
        }
        return (int)(bytes / 4u);
    }
    slot = (uint32_t)gen_frame_alloc(g, (int)bytes);
    offset = slot;
    for (arg = n->args; arg != NULL; arg = arg->next) {
        if (type_is_record(arg->type)) {
            gen_imm(g, OP_LEAL, offset);
            gen_copy_value(g, arg, arg->type);
            gen_op(g, OP_DROP);
        } else {
            gen_expr(g, arg);
            gen_imm(g, OP_STL, offset);
        }
        offset += arg_bytes(arg->type);
    }
    gen_imm(g, OP_LEAL, slot);
    return 1;
}

void gen_call(Gen *g, Node *n)
{
    Obj *callee = direct_callee(n);
    int words = 0;
    int push = n->type->kind == TY_VOID ? 0 : 1;

    if (!g->inline_scan && g->inline_static_leaves && callee != NULL &&
        callee->inline_policy != INLINE_NEVER && callee->inline_policy != INLINE_ALWAYS &&
        gen_inline_static_call(g, n, callee)) {
        return;
    }
    /* Isolate the caller before evaluating arguments, including nested calls. */
    gen_op(g, OP_SAVE);
    if (type_is_record(n->type)) {
        if (n->obj == NULL) {
            gen_internal_error(n, "a record result outside a function");
            return;
        }
        gen_imm(g, OP_LEAL, (uint32_t)gen_slot(g, n->obj));
        words++;
    }
    words += gen_args(g, n);
    if (callee != NULL) {
        if (g->inline_scan) {
            n->value = (uint32_t)g->im->count + 2;
        } else if (g->inline_planned && n->value == 1 &&
                   (g->inline_depth == 0 || callee->inline_policy == INLINE_ALWAYS)) {
            gen_inline_body(g, callee, n);
            gen_op(g, OP_RESTORE);
            return;
        }
        gen_jump(g, OP_CALL, gen_obj_ref(g, callee));
        gen_set_effect(g, g->im->count - 1, words, push);
        gen_op(g, OP_RESTORE);
        return;
    }
    gen_expr(g, n->lhs);
    if (g->inline_scan) {
        n->value = (uint32_t)g->im->count + 2;
    }
    gen_op(g, OP_CALLI);
    gen_set_effect(g, g->im->count - 1, words + 1, push);
    gen_op(g, OP_RESTORE);
}

/* Copy named parameters into the callee's own slots. The remaining words stay in the
 * caller's frame for the duration of the call. va_start only needs their base address. */
static void receive_block(Gen *g, Obj *fn)
{
    uint32_t block = (uint32_t)gen_frame_alloc(g, 4);
    uint32_t offset = 0;
    Obj *p;

    gen_imm(g, OP_STL, block);
    for (p = fn->params; p != NULL; p = p->next_param) {
        int record = type_is_record(p->type);
        uint32_t slot = (uint32_t)gen_slot(g, p);

        if (record) {
            gen_imm(g, OP_LEAL, slot);
        }
        gen_imm(g, OP_LDL, block);
        gen_add_const(g, offset);
        if (record) {
            gen_copy(g, p->type);
            gen_op(g, OP_DROP);
        } else {
            gen_op(g, OP_LOAD);
            gen_imm(g, OP_STL, slot);
        }
        offset += arg_bytes(p->type);
    }
    if (fn->type->is_variadic) {
        gen_imm(g, OP_LDL, block);
        gen_add_const(g, offset);
        gen_imm(g, OP_STL, (uint32_t)g->va_slot);
    }
}

static void receive_regs(Gen *g, Obj *fn)
{
    Obj **params;
    Obj *p;
    int count = 0;

    for (p = fn->params; p != NULL; p = p->next_param) {
        count++;
    }
    params = malloc(sizeof *params * (size_t)(count > 0 ? count : 1));
    if (params == NULL) {
        abort();
    }
    count = 0;
    for (p = fn->params; p != NULL; p = p->next_param) {
        params[count++] = p;
    }
    while (count > 0) {
        p = params[--count];
        if (type_is_record(p->type)) {
            gen_pop_record(g, gen_slot(g, p), p->type->size);
        } else {
            gen_imm(g, OP_STL, (uint32_t)gen_slot(g, p));
        }
    }
    free(params);
}

void gen_prologue_args(Gen *g, Obj *fn)
{
    if (gen_arg_block(fn->type)) {
        receive_block(g, fn);
    } else {
        receive_regs(g, fn);
    }
    if (type_is_record(fn->type->base)) {
        gen_imm(g, OP_STL, (uint32_t)g->ret_slot);
    }
}

void gen_va_start(Gen *g, Node *n)
{
    gen_imm(g, OP_LDL, (uint32_t)g->va_slot);
    gen_addr(g, n->lhs);
    gen_op(g, OP_STORE);
}

/* ap -> the argument's address, advancing ap past its words; a scalar is then loaded. */
void gen_va_arg(Gen *g, Node *n)
{
    const Type *t = n->type;
    uint32_t step = type_is_record(t) ? ((uint32_t)t->size + 3u) & ~3u : 4u;

    if (g->loop_stack != NULL) {
        loop_stack_unsafe_memory(g->loop_stack);
    }
    gen_addr(g, n->lhs);
    gen_op(g, OP_DUP);
    gen_op(g, OP_LOAD);
    gen_op(g, OP_DUP);
    gen_imm(g, OP_LIT, step);
    gen_op(g, OP_ADD);
    gen_op(g, OP_ROT);
    gen_op(g, OP_STORE);
    if (!type_is_record(t)) {
        gen_op(g, OP_LOAD);
        gen_convert(g, ty_uint, t);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
