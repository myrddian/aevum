/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "logo.h"
#include "words.h"

static bool checking;

Frame *push(int kind)
{
    if (vm.depth == CALLS) {
        fail("Too many nested calls. When should I stop?");
        return &vm.stack[CALLS - 1];
    }
    Frame *f = &vm.stack[vm.depth++];
    memset(f, 0, sizeof(Frame));
    f->kind = kind;
    f->line = vm.line;
    return f;
}

void finish(Value result)
{
    vm.result = result;
    if (vm.depth) {
        vm.depth--;
    }
}

void cancel(void)
{
    world->bindings = vm.globals;
    vm.depth = 0;
    vm.calls = 0;
    vm.pc = 0;
    vm.result = 0;
    vm.waiting = 0;
    vm.delay = 0;
    vm.paused = false;
    key_count = 0;
    motion.kind = 0;
    silence();
    dirty = true;
}

void execute(const char *source, bool prompt, bool step)
{
    vm.globals = world->bindings;
    cancel();
    vm.error[0] = 0;
    vm.prompt = prompt;
    vm.step = step;
    vm.active[0] = 0;
    vm.location = 0;
    vm.assignment = 0;
    vm.repeat = 0;
    collect();
    if (install(source, !prompt, &vm.pc)) {
        push(BLOCK);
    }
}

static void block(Frame *f)
{
    if (!checking && f->state && vm.result) {
        if (vm.prompt && vm.depth == 1) {
            say(display(vm.result, true), true);
        } else {
            fail("What should I do with this result? Try PRINT.");
            return;
        }
    }
    if (vm.pc <= NIL) {
        finish(0);
        return;
    }
    f->state = 1;
    push(EXPR);
}

static void identify(Frame *f, Value name)
{
    const char *s = text_of(name);
    f->name = name;
    f->op = primitive(s);
    if (f->op) {
        f->need = arity(f->op);
    } else {
        int index = find_proc(name);
        if (index < 0) {
            if (same(s, "FORWRD")) {
                fail("I don't know FORWRD. Did you mean FORWARD?");
            } else {
                problem("I don't know ", s);
            }
            return;
        }
        f->op = -index - 1;
        f->need = world->proc[index].arity;
    }
}

static void atom(Frame *f)
{
    if (vm.pc <= NIL || same(text_of(first(vm.pc)), ")")) {
        if (vm.depth > 1 && vm.stack[vm.depth - 2].op == L_FORWARD) {
            fail("How far should I go? Try FD 50.");
        } else {
            fail("I need another input.");
        }
        return;
    }
    vm.line = source_line(vm.pc);
    Value v = first(vm.pc);
    vm.pc = rest(vm.pc);
    const char *s = text_of(v);
    int n;
    f->state = 1;
    if (checking && (*s == '"' || *s == ':')) {
        vm.result = NIL;
    } else if (list(v) || decimal(s, &n)) {
        vm.result = v;
    } else if (*s == '"') {
        vm.result = word(s + 1);
    } else if (*s == ':') {
        int i = variable(s + 1);
        if (i < 0 || !world->vars[i].value) {
            problem("Give a value to ", s + 1);
        } else {
            vm.result = world->vars[i].value;
        }
    } else if (*s == '(') {
        f->state = 2;
        Value next = first(vm.pc);
        if (variadic(primitive(text_of(next)))) {
            vm.pc = rest(vm.pc);
            Frame *call = push(CALL);
            identify(call, next);
            call->base = 1;
        } else {
            push(EXPR);
        }
    } else if (*s >= '0' && *s <= '9') {
        fail("Check this number or its size.");
    } else {
        Frame *call = push(CALL);
        if (same(s, "-")) {
            call->op = L_MINUS;
            call->need = 1;
        } else {
            identify(call, v);
        }
    }
}

static void expression(Frame *f)
{
    if (!f->state) {
        atom(f);
        return;
    }
    if (f->state == 2) {
        if (!same(text_of(first(vm.pc)), ")")) {
            fail("Finish this expression with ).");
            return;
        }
        vm.pc = rest(vm.pc);
        f->state = 1;
    }
    if (f->state == 3) {
        if (!vm.result) {
            fail("The right side needs a value.");
            return;
        }
        f->arg[1] = vm.result;
        f->count = 2;
        f->state = 1;
        vm.result = checking ? NIL : calculate(f);
    }
    int prec = precedence(first(vm.pc));
    if (prec <= f->floor || !vm.result) {
        finish(vm.result);
        return;
    }
    if (prec == 1 && f->index) {
        fail("Group comparisons with parentheses.");
        return;
    }
    if (prec == 1) {
        f->index = 1;
    }
    f->op = primitive(text_of(first(vm.pc)));
    f->arg[0] = vm.result;
    f->state = 3;
    vm.pc = rest(vm.pc);
    push(EXPR)->floor = prec;
}

static void call(Frame *f)
{
    if (f->state) {
        if (!vm.result) {
            fail("This input did not give a value.");
            return;
        }
        f->arg[f->count++] = vm.result;
    }
    if (f->count < f->need || (f->base && !same(text_of(first(vm.pc)), ")"))) {
        if (f->count == ARGS) {
            fail("Too many inputs.");
            return;
        }
        f->state = 1;
        Frame *e = push(EXPR);
        if (f->op == L_MINUS && !f->name) {
            e->floor = 3;
        }
        return;
    }
    invoke(f);
}

void invoke(Frame *f)
{
    vm.line = f->line;
    f->state = 0;
    if (checking) {
        finish(NIL);
        return;
    }
    vm.location = f->name ? world->space->cell[f->name].source : 0;
    vm.width = strlen(text_of(f->name));
    if (f->op < 0) {
        copy_text(vm.active, text_of(f->name), sizeof vm.active);
        if (vm.calls >= 256) {
            problem("Too many calls to ", text_of(f->name));
            return;
        }
        vm.calls++;
        Procedure *p = &world->proc[-f->op - 1];
        f->kind = USER;
        f->base = world->bindings;
        Value args = p->args;
        for (int i = 0; i < p->arity; i++) {
            bind(first(args), f->arg[i], true);
            args = rest(args);
        }
        child(f, p->body, USER);
        return;
    }
    copy_text(vm.active, spelling(f->op), sizeof vm.active);
    int depth = vm.depth;
    if (f->op <= L_FALSE || f->op >= L_EQ) {
        finish(calculate(f));
    } else if (f->op <= L_SENTENCE) {
        sequence_op(f);
    } else if (f->op >= L_FORWARD) {
        draw_command(f);
    } else {
        perform(f);
    }
    if (vm.depth < depth && !vm.result) {
        vm.boundary = true;
    }
}

void child(Frame *f, Value code, int kind)
{
    if (!list(code)) {
        fail("Give me a list of instructions.");
        return;
    }
    f->kind = kind;
    f->cursor = vm.pc;
    vm.pc = code;
    push(BLOCK);
}

void apply_call(Value name, Value args)
{
    Frame *f = push(CALL);
    identify(f, name);
    if (!list(args)) {
        fail("APPLY needs a list of inputs.");
        return;
    }
    while (args > NIL && f->count < ARGS) {
        f->arg[f->count++] = first(args);
        args = rest(args);
    }
    if (args > NIL || f->count < f->need ||
        (f->count > f->need && (f->op <= 0 || !variadic(f->op)))) {
        fail("Check the number of inputs.");
        return;
    }
    /* Trampoline even APPLY of APPLY through the evaluator stack. */
    f->need = f->count;
}

static void transition(void)
{
    Frame *f = &vm.stack[vm.depth - 1];
    switch (f->kind) {
    case BLOCK:
        block(f);
        break;
    case EXPR:
        expression(f);
        break;
    case CALL:
        call(f);
        break;
    default:
        perform(f);
        break;
    }
}

/* Walk the actual argument parser without side effects. Only the structure of
 * literal lists is known here. A list used as code resolves names at RUN. */
bool syntax(Value code)
{
    checking = true;
    vm.pc = code;
    push(BLOCK);
    while (vm.depth && !vm.error[0]) {
        transition();
    }
    checking = false;
    vm.depth = 0;
    vm.result = 0;
    vm.pc = 0;
    return !vm.error[0];
}

void advance(void)
{
    if (vm.paused || vm.waiting || vm.delay || motion.kind || !vm.depth) {
        return;
    }
    vm.boundary = false;
    for (int i = 0; i < 64 && vm.depth && !vm.error[0]; i++) {
        Space *s = world->space;
        if (s->used > CELLS - 512 || s->length > LETTERS - 4096) {
            collect();
            if (world->space->used > CELLS - 512 || world->space->length > LETTERS - 4096) {
                fail("Too much data. Try a smaller program.");
                break;
            }
        }
        transition();
        if (vm.delay || motion.kind || vm.waiting || (vm.step && vm.boundary)) {
            break;
        }
    }
    if (vm.error[0] || !vm.depth) {
        cancel();
    } else if (vm.step && !motion.kind && !vm.delay && !vm.waiting) {
        vm.paused = true;
        dirty = true;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
