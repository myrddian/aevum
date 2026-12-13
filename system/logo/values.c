/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "logo.h"

World *world;
Engine vm;
static Space spare;
static Space *copy = &spare;
static int forwarded[CELLS];

void copy_text(char *to, const char *from, int cap)
{
    int len = strlen(from);
    if (len >= cap) {
        len = cap - 1;
    }
    memmove(to, from, len);
    to[len] = 0;
}

void problem(const char *prefix, const char *word)
{
    if (!vm.error[0]) {
        copy_text(vm.error, prefix, sizeof vm.error);
        int len = strlen(vm.error);
        copy_text(vm.error + len, word, sizeof vm.error - len);
    }
}

void fail(const char *msg)
{
    problem(msg, "");
}

int upper(int c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

bool same(const char *a, const char *b)
{
    while (*a && upper(*a) == upper(*b)) {
        a++;
        b++;
    }
    return !*a && !*b;
}

bool valid_name(const char *s)
{
    int i = 0;
    while (s[i]) {
        int c = upper(s[i]);
        if (c < 'A' || c > 'Z') {
            if (!i || (!(c >= '0' && c <= '9') && c != '_' && !(c == '?' && !s[i + 1]))) {
                return false;
            }
        }
        i++;
    }
    return i > 0;
}

void fresh(World *w, Space *space)
{
    w->space = space;
    w->bindings = 0;
    w->procedures = 0;
    w->seed = 1;
    w->program = 0;
    space->used = 2;
    space->length = 1;
    space->text[0] = 0;
}

Value pair(Value head, Value tail)
{
    Space *s = world->space;
    if (s->used >= CELLS) {
        fail("Too much data. Try a shorter list.");
        return 0;
    }
    Value n = s->used++;
    s->cell[n].first = head;
    s->cell[n].rest = tail;
    s->cell[n].source = head < 0 ? 0 : vm.line;
    return n;
}

Value word(const char *str)
{
    Space *s = world->space;
    int size = strlen(str) + 1;
    if (s->length + size > LETTERS) {
        fail("Out of room for words.");
        return 0;
    }
    int offset = s->length;
    memcpy(s->text + offset, str, size);
    s->length += size;
    return pair(-offset, 0);
}

bool list(Value v)
{
    return v && world->space->cell[v].first >= 0;
}

Value first(Value v)
{
    return v > NIL && list(v) ? world->space->cell[v].first : 0;
}

Value rest(Value v)
{
    return v > NIL && list(v) ? world->space->cell[v].rest : NIL;
}

const char *text_of(Value v)
{
    return list(v) ? "" : world->space->text + (-world->space->cell[v].first);
}

int length_of(Value v)
{
    if (!list(v)) {
        return strlen(text_of(v));
    }
    int n = 0;
    while (v > NIL) {
        n++;
        v = rest(v);
    }
    return n;
}

void append(Value *head, Value *tail, Value v)
{
    Value next = pair(v, NIL);
    if (!next) {
        return;
    }
    if (*tail > NIL) {
        world->space->cell[*tail].rest = next;
    } else {
        *head = next;
    }
    *tail = next;
}

/* Copy reachable cells only between evaluator transitions. Suspended lessons
 * keep their own space. No C pointers into a space survive a transition. */
static Value relocate(Value v)
{
    if (v <= NIL) {
        return v;
    }
    if (forwarded[v]) {
        return forwarded[v];
    }
    int id = copy->used++;
    forwarded[v] = id;
    Cell *c = &copy->cell[id];
    *c = world->space->cell[v];
    if (c->first < 0) {
        const char *s = text_of(v);
        c->first = -copy->length;
        strcpy(copy->text + copy->length, s);
        copy->length += strlen(s) + 1;
    }
    return id;
}

void collect(void)
{
    Space *old = world->space;
    memset(forwarded, 0, old->used * sizeof(int));
    copy->used = 2;
    copy->length = 1;
    copy->text[0] = 0;
    vm.pc = relocate(vm.pc);
    vm.result = relocate(vm.result);
    for (int i = 0; i < world->procedures; i++) {
        Procedure *p = &world->proc[i];
        p->name = relocate(p->name);
        p->args = relocate(p->args);
        p->body = relocate(p->body);
    }
    for (int i = 0; i < world->bindings; i++) {
        Binding *b = &world->vars[i];
        b->name = relocate(b->name);
        b->value = relocate(b->value);
    }
    for (int i = 0; i < vm.depth; i++) {
        Frame *f = &vm.stack[i];
        f->name = relocate(f->name);
        f->cursor = relocate(f->cursor);
        f->out = relocate(f->out);
        f->tail = relocate(f->tail);
        for (int j = 0; j < ARGS; j++) {
            f->arg[j] = relocate(f->arg[j]);
        }
    }
    for (int i = 2; i < copy->used; i++) {
        Cell *c = &copy->cell[i];
        if (c->first >= 0) {
            c->first = relocate(c->first);
            c->rest = relocate(c->rest);
        }
    }
    world->space = copy;
    copy = old;
}

int variable(const char *name)
{
    for (int i = world->bindings - 1; i >= 0; i--) {
        if (same(name, text_of(world->vars[i].name))) {
            return i;
        }
    }
    return -1;
}

void bind(Value name, Value value, bool local)
{
    const char *s = text_of(name);
    if (!valid_name(s)) {
        fail("Use a word for a name.");
        return;
    }
    int frame = vm.depth - 1;
    while (frame >= 0 && vm.stack[frame].kind != USER) {
        frame--;
    }
    if (local && frame < 0) {
        fail("Use LOCAL inside a procedure.");
        return;
    }
    int i = variable(s);
    bool create = i < 0 || (local && i < vm.stack[frame].base);
    if (create) {
        if (world->bindings >= BINDINGS) {
            fail("Too many names.");
            return;
        }
        i = world->bindings++;
        if (!local) {
            i = vm.globals++;
            memmove(world->vars + i + 1, world->vars + i,
                    (world->bindings - i - 1) * sizeof(Binding));
            for (int j = 0; j < vm.depth; j++) {
                if (vm.stack[j].kind == USER) {
                    vm.stack[j].base++;
                }
            }
        }
        world->vars[i].name = name;
    }
    if (vm.step && vm.depth) {
        vm.assignment = i + 1;
        vm.before[0] = 0;
        if (!create) {
            preview_value(vm.before, sizeof vm.before, world->vars[i].value);
        }
    }
    world->vars[i].value = value;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
