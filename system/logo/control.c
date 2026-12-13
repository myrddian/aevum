/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "logo.h"
#include "words.h"

static void leave(Value v)
{
    while (vm.depth) {
        Frame *f = &vm.stack[vm.depth - 1];
        if (f->kind == USER) {
            vm.calls--;
            world->bindings = f->base;
            vm.pc = f->cursor;
            finish(v);
            return;
        }
        vm.depth--;
    }
    if (v) {
        fail("OUTPUT goes inside a procedure.");
    }
    vm.result = 0;
}

static void loop(Frame *f)
{
    if (f->kind == CALL) {
        f->kind = LOOP;
        f->cursor = vm.pc;
        f->index = 0;
        if (f->op == L_REPEAT) {
            f->need = integer(f->arg[0]);
            if (f->need < 0) {
                fail("Use a positive count or zero.");
                return;
            }
        }
    }
    if (f->op == L_WHILE) {
        if (!f->state) {
            if (!list(f->arg[0])) {
                fail("WHILE needs a test list.");
                return;
            }
            f->state = 1;
            vm.pc = f->arg[0];
            push(EXPR);
            return;
        }
        if (vm.pc > NIL) {
            fail("Use one test in WHILE.");
            return;
        }
        if (!truth(vm.result)) {
            vm.pc = f->cursor;
            finish(0);
            return;
        }
        f->state = 0;
    }
    if (f->op == L_REPEAT && f->index == f->need) {
        vm.pc = f->cursor;
        finish(0);
        return;
    }
    vm.pc = f->arg[f->op == L_FOREVER ? 0 : 1];
    if (!list(vm.pc)) {
        fail("Use brackets around the instructions.");
        return;
    }
    if (f->op == L_REPEAT) {
        f->index++;
        vm.repeat = f->index;
    }
    push(BLOCK);
}

static void each(Frame *f)
{
    if (f->kind == CALL) {
        if (!list(f->arg[1])) {
            fail("The second input must be a list.");
            return;
        }
        f->kind = EACH;
        f->out = NIL;
        if (f->op == L_REDUCE) {
            if (f->arg[1] == NIL) {
                fail("REDUCE needs a nonempty list.");
                return;
            }
            f->out = first(f->arg[1]);
            f->arg[1] = rest(f->arg[1]);
        }
    } else {
        if ((f->op == L_FOREACH) != (vm.result == 0)) {
            fail("Check the procedure's output.");
            return;
        }
        if (f->op == L_MAP) {
            append(&f->out, &f->tail, vm.result);
        }
        if (f->op == L_FILTER && truth(vm.result)) {
            append(&f->out, &f->tail, first(f->arg[1]));
        }
        if (f->op == L_REDUCE) {
            f->out = vm.result;
        }
        f->arg[1] = rest(f->arg[1]);
    }
    if (f->arg[1] <= NIL) {
        finish(f->op == L_FOREACH ? 0 : f->out);
        return;
    }
    Value args = pair(first(f->arg[1]), NIL);
    if (f->op == L_REDUCE) {
        args = pair(f->out, args);
    }
    apply_call(f->arg[0], args);
}

static Value directory(bool globals)
{
    Value names[BINDINGS];
    int count = globals ? vm.globals : world->procedures;
    for (int i = 0; i < count; i++) {
        Value name = globals ? world->vars[i].name : world->proc[i].name;
        int j = i;
        while (j && strcmp(text_of(names[j - 1]), text_of(name)) > 0) {
            names[j] = names[j - 1];
            j--;
        }
        names[j] = name;
    }
    Value out = NIL;
    while (count) {
        out = pair(names[--count], out);
    }
    return out;
}

static Value procedure_text(Value name, bool print)
{
    int i = find_proc(name);
    if (i < 0) {
        fail("Which procedure?");
        return 0;
    }
    Procedure *p = &world->proc[i];
    Value result = pair(p->args, NIL), tail = result;
    if (print) {
        say("TO ", false);
        say(text_of(p->name), false);
        for (Value a = p->args; a > NIL; a = rest(a)) {
            say(" :", false);
            say(text_of(first(a)), false);
        }
        say("", true);
    }
    Value body = p->body;
    while (body > NIL && !vm.error[0]) {
        int line = source_line(body);
        Value row = NIL, last = 0;
        while (body > NIL && source_line(body) == line) {
            append(&row, &last, first(body));
            body = rest(body);
        }
        append(&result, &tail, row);
        if (print) {
            say(display(row, false), true);
        }
    }
    if (print) {
        say("END", true);
        return 0;
    }
    return result;
}

static void environment(Frame *f)
{
    Value a = f->arg[0], b = f->arg[1], v = 0;
    int op = f->op;
    switch (op) {
    case L_THING: {
        int i = variable(text_of(a));
        if (i < 0 || !world->vars[i].value) {
            problem("Give a value to ", text_of(a));
        } else {
            v = world->vars[i].value;
        }
        break;
    }
    case L_LOCAL:
    case L_LOCALMAKE:
    case L_MAKE:
        bind(a, b, op != L_MAKE);
        break;
    case L_OUTPUT:
    case L_STOP:
        leave(a);
        return;
    case L_REPCOUNT:
        for (int i = vm.depth - 1; i >= 0; i--) {
            Frame *frame = &vm.stack[i];
            if (frame->kind == LOOP && frame->op == L_REPEAT) {
                finish(numeric(frame->index * UNIT));
                return;
            }
        }
        fail("Use REPCOUNT inside REPEAT.");
        break;
    case L_PROCEDURES:
    case L_GLOBALS:
        v = directory(op == L_GLOBALS);
        break;
    case L_TEXT:
    case L_PO:
        v = procedure_text(a, op == L_PO);
        break;
    }
    finish(v);
}

static void dispatch(Frame *f)
{
    Value a = f->arg[0], b = f->arg[1], v = 0;
    int op = f->op;
    switch (op) {
    case L_IF:
    case L_IFELSE:
        if (truth(a)) {
            child(f, b, INLINE);
            return;
        }
        if (op == L_IFELSE) {
            child(f, f->arg[2], INLINE);
            return;
        }
        break;
    case L_RUN:
        child(f, a, INLINE);
        return;
    case L_RUNRESULT:
        if (!list(a)) {
            fail("RUNRESULT needs a list.");
            return;
        }
        f->kind = TEST;
        f->cursor = vm.pc;
        vm.pc = a;
        push(EXPR);
        return;
    case L_APPLY:
        finish(0);
        apply_call(a, b);
        return;
    case L_REPEAT:
    case L_FOREVER:
    case L_WHILE:
        loop(f);
        return;
    case L_MAP:
    case L_FOREACH:
    case L_FILTER:
    case L_REDUCE:
        each(f);
        return;
    }
    finish(v);
}

void perform(Frame *f)
{
    if (f->kind == USER) {
        leave(0);
    } else if (f->kind == INLINE) {
        vm.pc = f->cursor;
        finish(0);
    } else if (f->kind == TEST) {
        if (vm.pc > NIL) {
            fail("Use one expression in RUNRESULT.");
        }
        vm.pc = f->cursor;
        finish(vm.result ? pair(vm.result, NIL) : NIL);
    } else if (f->op <= L_GLOBALS || f->op == L_TEXT || f->op == L_PO) {
        environment(f);
    } else if (f->op >= L_PRINT) {
        logo_io(f);
    } else {
        dispatch(f);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
