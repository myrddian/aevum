/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "logo.h"

#define NEST 64
static Procedure pending[PROCS], previous_table[PROCS];
static char token[LINE];

static bool blank(int c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static bool special(int c)
{
    return c && strchr("[]();+-*/=<>", c) != NULL;
}

static const char *scan(const char *p, bool spaced)
{
    int n = 0;
    if (special(*p) && !(*p == '-' && spaced && (p[1] == '.' || (p[1] >= '0' && p[1] <= '9')))) {
        token[n++] = *p++;
        if ((token[0] == '<' && (*p == '=' || *p == '>')) || (token[0] == '>' && *p == '=')) {
            token[n++] = *p++;
        }
    } else {
        if (*p == '-') {
            token[n++] = *p++;
        }
        while (*p && !blank(*p) && !special(*p)) {
            if (n == LINE - 1) {
                fail("This word is too long.");
                break;
            }
            if (*p == '\\' && p[1]) {
                p++;
            }
            token[n++] = *p++;
        }
    }
    token[n] = 0;
    return p;
}

static Value tokens(const char *s, uint32_t origin)
{
    const char *start = s;
    Value heads[NEST], tails[NEST];
    int depth = 0;
    bool spaced = true;
    heads[0] = NIL;
    tails[0] = 0;
    vm.line = 1;
    while (*s && !vm.error[0]) {
        if (*s == ';') {
            while (*s && *s != '\n') {
                s++;
            }
        } else if (blank(*s) || (*s == '\\' && s[1] == '\n')) {
            if (*s == '\\') {
                s++;
            }
            if (*s == '\n') {
                vm.line++;
            }
            s++;
            spaced = true;
        } else if (*s == '[') {
            if (++depth >= NEST) {
                fail("Too many brackets inside brackets.");
                return NIL;
            }
            heads[depth] = NIL;
            tails[depth] = 0;
            spaced = true;
            s++;
        } else if (*s == ']') {
            if (!depth) {
                fail("This ] has no opening [.");
                return NIL;
            }
            depth--;
            append(&heads[depth], &tails[depth], heads[depth + 1]);
            spaced = false;
            s++;
        } else {
            const char *next = scan(s, spaced);
            spaced = *s == '(';
            Value v = word(token);
            if (v && origin) {
                world->space->cell[v].source = origin | (uint32_t)(s - start);
            }
            append(&heads[depth], &tails[depth], v);
            s = next;
        }
    }
    if (depth) {
        fail("Finish the list with ].");
    }
    return heads[0];
}

Value read_code(const char *s)
{
    return tokens(s, 0);
}

/* Return a positive nesting count only when more input is needed. */
int incomplete(const char *s)
{
    int brackets = 0, groups = 0;
    bool definition = false;
    bool start = true;
    while (*s) {
        if (*s == ';') {
            while (*s && *s != '\n') {
                s++;
            }
            continue;
        }
        if (*s == '\\') {
            if (!s[1]) {
                return 1;
            }
            s += 2;
            start = false;
            continue;
        }
        if (start && !brackets && !blank(*s)) {
            const char *p = scan(s, true);
            if (same(token, "TO")) {
                definition = true;
            }
            if (same(token, "END")) {
                definition = false;
            }
            start = false;
            if (!special(*s)) {
                s = p;
                continue;
            }
        }
        if (*s == '[') {
            brackets++;
        }
        if (*s == ']') {
            brackets--;
        }
        if (!brackets && *s == '(') {
            groups++;
        }
        if (!brackets && *s == ')') {
            groups--;
        }
        if (brackets < 0 || groups < 0) {
            return 0;
        }
        if (*s++ == '\n') {
            start = true;
        }
    }
    return brackets + groups + definition;
}

static int lookup(Procedure *table, int count, Value name)
{
    for (int i = 0; i < count; i++) {
        if (same(text_of(table[i].name), text_of(name))) {
            return i;
        }
    }
    return -1;
}

int find_proc(Value name)
{
    return lookup(world->proc, world->procedures, name);
}

int source_line(Value code)
{
    return code > NIL ? world->space->cell[code].source : 0;
}

static bool keyword(Value code, const char *name)
{
    return same(text_of(first(code)), name);
}

static Value definition(Procedure *p, Value code)
{
    p->start = source_line(code);
    code = rest(code);
    p->name = first(code);
    const char *name = text_of(p->name);
    if (source_line(code) != p->start || !valid_name(name) || primitive(name) || same(name, "TO") ||
        same(name, "END")) {
        fail("Choose a new word after TO.");
        return NIL;
    }
    p->arity = 0;
    p->args = NIL;
    Value tail = 0;
    code = rest(code);
    while (source_line(code) == p->start) {
        const char *s = text_of(first(code));
        if (*s != ':' || !valid_name(s + 1) || p->arity >= ARGS) {
            fail("Use inputs like :SIZE after the name.");
            return NIL;
        }
        for (Value a = p->args; a > NIL; a = rest(a)) {
            if (same(text_of(first(a)), s + 1)) {
                fail("Repeated input name.");
                return NIL;
            }
        }
        append(&p->args, &tail, word(s + 1));
        p->arity++;
        code = rest(code);
    }
    p->body = NIL;
    tail = 0;
    int previous = p->start;
    while (code > NIL) {
        vm.line = source_line(code);
        if (keyword(code, "END")) {
            if (previous == vm.line || source_line(rest(code)) == vm.line) {
                fail("Put END on its own line.");
            }
            p->end = vm.line;
            return rest(code);
        }
        if (keyword(code, "TO")) {
            break;
        }
        append(&p->body, &tail, first(code));
        previous = vm.line;
        code = rest(code);
    }
    problem("Add END after ", name);
    return NIL;
}

static bool validate(int count, Value *program)
{
    int old = world->procedures;
    memcpy(previous_table, world->proc, old * sizeof(Procedure));
    memcpy(world->proc, pending, count * sizeof(Procedure));
    world->procedures = count;
    Value main = *program;
    bool ok = syntax(main);
    for (int i = 0; ok && i < count; i++) {
        ok = syntax(pending[i].body);
    }
    if (!ok) {
        memcpy(world->proc, previous_table, old * sizeof(Procedure));
        world->procedures = old;
        return false;
    }
    *program = main;
    return true;
}

bool install(const char *source, bool replace, Value *program)
{
    static uint32_t sequence;
    sequence += 65536u;
    if (!sequence) {
        sequence = 65536u;
    }
    vm.origin = sequence;
    Value code = tokens(source, sequence), tail = 0;
    *program = NIL;
    int count = replace ? 0 : world->procedures;
    memcpy(pending, world->proc, count * sizeof(Procedure));
    int previous = 0;
    while (code > NIL && !vm.error[0]) {
        vm.line = source_line(code);
        if (keyword(code, "TO")) {
            if (previous == vm.line) {
                fail("Start TO on a new line.");
                break;
            }
            Procedure p;
            code = definition(&p, code);
            if (vm.error[0]) {
                break;
            }
            int i = lookup(pending, count, p.name);
            if (i >= 0 && replace) {
                problem("Two definitions of ", text_of(p.name));
                break;
            }
            if (i < 0) {
                i = count++;
            }
            if (i >= PROCS) {
                fail("Too many procedures.");
                break;
            }
            pending[i] = p;
        } else {
            if (keyword(code, "END")) {
                fail("END needs a TO first.");
                break;
            }
            append(program, &tail, first(code));
            code = rest(code);
        }
        previous = vm.line;
    }
    if (vm.error[0]) {
        return false;
    }
    if (!replace && count == world->procedures && !strchr(source, '\n')) {
        return true;
    }
    bool ok = validate(count, program);
    if (ok && replace) {
        world->program = sequence;
    }
    return ok;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
