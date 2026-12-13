/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "media.h"

#include <string.h>

#define MAX_NAMES 128
#define MAX_CELLS 512

typedef struct {
    char name[NAME_SIZE]; // Up to 31 characters and an optional $ suffix.
    int first;
    int upper; // -1 for scalars
} Symbol;

static Symbol names[MAX_NAMES];
static int used_names;
static Cell cells[MAX_CELLS];
static int used_cells;

// Globals grow upwards. Each call reserves scalar slots from the other end.
// Pointers held by suspended loops stay stable across calls.
static int local_count;
static int scopes[MAX_FRAMES + 1];
static int scope_depth;

void clear_scopes(void)
{
    scope_depth = 0;
    local_count = 0;
}

void enter_scope(void)
{
    scopes[++scope_depth] = local_count;
}

void leave_scope(void)
{
    local_count = scopes[scope_depth--];
}

Cell *local_cell(Parser *p, const char *name)
{
    if (!scope_depth) {
        fail(p, "LOCAL outside routine");
        return NULL;
    }
    for (int i = scopes[scope_depth]; i < local_count; i++) {
        if (!strcmp(names[MAX_NAMES - 1 - i].name, name)) {
            fail(p, "Duplicate local");
            return NULL;
        }
    }
    if (local_count + used_names == MAX_NAMES || local_count + used_cells == MAX_CELLS) {
        fail(p, "Variable storage full");
        return NULL;
    }
    local_count++;
    Symbol *sym = &names[MAX_NAMES - local_count];
    strcpy(sym->name, name);
    sym->first = MAX_CELLS - local_count;
    sym->upper = -1;
    Cell *cell = &cells[sym->first];
    cell->number = 0;
    cell->text[0] = 0;
    return cell;
}

void locals(Parser *p)
{
    do {
        char name[NAME_SIZE];
        identifier(p, name);
        if (!p->error) {
            local_cell(p, name);
        }
    } while (!p->error && take(p, ','));
    finished(p);
}

void clear_values(void)
{
    used_names = 0;
    used_cells = 0;
    seed_random(1);
}

static const char *name_end(const char *s)
{
    while (letter(*s) || digit(*s) || *s == '_') {
        s++;
    }
    return s;
}

bool string_start(Parser *p)
{
    return peek(p) == '"' || (letter(*p->at) && *name_end(p->at) == '$');
}

void identifier(Parser *p, char *name)
{
    if (!letter(peek(p)) || keyword(p, "RND")) {
        fail(p, "Expected variable");
        return;
    }
    const char *start = p->at;
    const char *end = name_end(start);
    if (end - start > NAME_SIZE - 2) {
        fail(p, "Name too long");
        return;
    }
    while (p->at < end) {
        *name++ = upper(*p->at++);
    }
    if (*p->at == '$') {
        *name++ = *p->at++;
    }
    *name = 0;
}

static Symbol *lookup(const char *name)
{
    for (int i = MAX_NAMES - local_count; i < MAX_NAMES; i++) {
        if (!strcmp(name, names[i].name)) {
            return &names[i];
        }
    }
    for (int i = 0; i < used_names; i++) {
        if (strcmp(name, names[i].name) == 0) {
            return &names[i];
        }
    }
    return NULL;
}

static Symbol *allocate(Parser *p, const char *name, int bound)
{
    int size = bound < 0 ? 1 : bound + 1;
    if (used_names + local_count == MAX_NAMES || size > MAX_CELLS - used_cells - local_count) {
        fail(p, "Variable storage full");
        return NULL;
    }
    Symbol *sym = &names[used_names++];
    strcpy(sym->name, name);
    sym->upper = bound;
    sym->first = used_cells;
    for (int i = 0; i < size; i++) {
        cells[used_cells].number = 0;
        cells[used_cells].text[0] = 0;
        used_cells++;
    }
    return sym;
}

void dimension(Parser *p)
{
    if (media_function(p) != GROUP) {
        fail(p, "Reserved function name");
        return;
    }
    char name[NAME_SIZE];
    identifier(p, name);
    if (p->error) {
        return;
    }
    int bound = argument(p);
    if (!finished(p)) {
        return;
    }
    if (bound < 0 || bound >= MAX_CELLS) {
        fail(p, "Invalid array bound");
    } else if (lookup(name)) {
        fail(p, "Name already in use");
    } else {
        allocate(p, name, bound);
    }
}

Cell *reference(Parser *p)
{
    char name[NAME_SIZE];
    identifier(p, name);
    if (p->error) {
        return NULL;
    }
    Symbol *sym = lookup(name);
    if (peek(p) == '(') {
        if (!sym || sym->upper < 0) {
            fail(p, "Array not dimensioned");
            return NULL;
        }
        int i = argument(p);
        if (i < 0 || i > sym->upper) {
            fail(p, "Subscript out of range");
        }
        return p->error ? NULL : &cells[sym->first + i];
    }
    if (!sym) {
        sym = allocate(p, name, -1);
    } else if (sym->upper >= 0) {
        fail(p, "Expected subscript");
        return NULL;
    }
    return sym ? &cells[sym->first] : NULL;
}

void string_literal(Parser *p, char *out)
{
    if (!take(p, '"')) {
        fail(p, "Expected quoted string");
        return;
    }
    while (*p->at) {
        char c = *p->at++;
        if (c == '"') {
            if (*p->at != '"') {
                *out = 0;
                return;
            }
            p->at++;
        }
        *out++ = c;
    }
    fail(p, "Missing closing quote");
}

void string_expression(Parser *p, char *out)
{
    int length = 0;
    do {
        char part[MAX_INPUT + 1];
        const char *s = part;
        if (peek(p) == '"') {
            string_literal(p, part);
        } else if (string_start(p)) {
            Cell *cell = reference(p);
            if (cell) {
                s = cell->text;
            }
        } else {
            fail(p, "Expected string");
        }
        if (p->error) {
            return;
        }
        int n = strlen(s);
        if (n > MAX_INPUT - length) {
            fail(p, "String too long");
            return;
        }
        memcpy(out + length, s, n + 1);
        length += n;
    } while (take(p, '+'));
}

int condition(Parser *p)
{
    if (!string_start(p)) {
        return expression(p);
    }
    char left[MAX_INPUT + 1], right[MAX_INPUT + 1];
    string_expression(p, left);
    bool equal = take(p, '=');
    if (!equal && !(take(p, '<') && take(p, '>'))) {
        fail(p, "Expected = or <>");
        return 0;
    }
    string_expression(p, right);
    return !p->error && ((strcmp(left, right) == 0) == equal);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
