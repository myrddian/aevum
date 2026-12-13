/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "basic.h"

#include <string.h>

#define MAX_DEFINITIONS 64

static Definition entries[MAX_DEFINITIONS];
static int count;
static bool indexed;

void invalidate_index(void)
{
    indexed = false;
}

static Definition *lookup(const char *name, DefinitionKind kind)
{
    for (int i = 0; i < count; i++) {
        if (entries[i].kind == kind && !strcmp(entries[i].name, name)) {
            return &entries[i];
        }
    }
    return NULL;
}

static void read_name(Parser *p, char *name)
{
    identifier(p, name);
    if (!p->error && strchr(name, '$')) {
        fail(p, "Expected plain name");
    }
}

static void parameters(Parser *p, Definition *entry)
{
    if (!take(p, '(') || take(p, ')')) {
        return;
    }
    do {
        if (entry->count == MAX_PARAMS) {
            fail(p, "Too many parameters");
            return;
        }
        char *name = entry->params[entry->count];
        identifier(p, name);
        if (p->error) {
            return;
        }
        for (int i = 0; i < entry->count; i++) {
            if (!strcmp(name, entry->params[i])) {
                fail(p, "Duplicate parameter");
                return;
            }
        }
        entry->count++;
    } while (take(p, ','));
    if (!take(p, ')')) {
        fail(p, "Expected )");
    }
}

static Definition *declare(Parser *p, int line, DefinitionKind kind)
{
    if (count == MAX_DEFINITIONS) {
        fail(p, "Too many definitions");
        return NULL;
    }
    Definition *entry = &entries[count];
    read_name(p, entry->name);
    if (p->error) {
        return NULL;
    }
    if (lookup(entry->name, kind)) {
        fail(p, "Duplicate definition");
        return NULL;
    }
    count++;
    entry->line = line;
    entry->end = line;
    entry->kind = kind;
    entry->count = 0;
    entry->formula = NULL;
    if (kind == LABEL) {
        if (peek(p) && *p->at != ':') {
            fail(p, "Expected : after label");
        }
        return NULL;
    }
    parameters(p, entry);
    if (kind == FUNCTION && take(p, '=')) {
        if (!peek(p)) {
            fail(p, "Expected function expression");
        }
        entry->formula = p->at;
        return NULL;
    }
    finished(p);
    return entry;
}

// Headers and terminators occupy physical lines. Index once so recursive calls
// and forward jumps never have to scan the source while the program runs.
bool index_program(Parser *p, int *line)
{
    if (indexed) {
        return true;
    }
    count = 0;
    Definition *open = NULL;
    for (int i = 0; i < program.count; i++) {
        Parser scan = {program.lines[i].text, NULL};
        if (take(&scan, '@')) {
            declare(&scan, i, LABEL);
        } else if (keyword(&scan, "DEF")) {
            if (open) {
                fail(&scan, "Nested definition");
            } else if (keyword(&scan, "PROC")) {
                open = declare(&scan, i, PROCEDURE);
            } else if (keyword(&scan, "FN")) {
                open = declare(&scan, i, FUNCTION);
            } else {
                fail(&scan, "Expected PROC or FN");
            }
        } else if (keyword(&scan, "ENDPROC") || keyword(&scan, "ENDFN")) {
            Parser end = {program.lines[i].text, NULL};
            if (!open || !keyword(&end, open->kind == PROCEDURE ? "ENDPROC" : "ENDFN")) {
                fail(&scan, "Unmatched routine end");
            } else if (finished(&scan)) {
                open->end = i;
                open = NULL;
            }
        }
        if (scan.error) {
            *line = i;
            fail(p, scan.error);
            return false;
        }
    }
    if (open) {
        *line = open->line;
        fail(p, open->kind == PROCEDURE ? "Missing ENDPROC" : "Missing ENDFN");
        return false;
    }
    indexed = true;
    return true;
}

const Definition *definition(Parser *p, DefinitionKind kind)
{
    int line;
    if (!index_program(p, &line)) {
        return NULL;
    }
    char name[NAME_SIZE];
    read_name(p, name);
    if (p->error) {
        return NULL;
    }
    Definition *entry = lookup(name, kind);
    if (!entry) {
        fail(p, kind == LABEL ? "Unknown label" : "Unknown routine");
    }
    return entry;
}

int skip_definition(int line)
{
    for (int i = 0; i < count; i++) {
        if (entries[i].line == line && entries[i].kind != LABEL) {
            return entries[i].end + 1;
        }
    }
    return -1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
