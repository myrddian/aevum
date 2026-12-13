/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "basic.h"

#include <string.h>

// Evaluate the entire argument list in the caller's scope before shadowing
// any names. A nested FN call in an argument gets its own scratch space.
#define ARG_LEVELS 12
static Cell arguments[ARG_LEVELS][MAX_PARAMS];
static int level;

static void read_arguments(Parser *p, const Definition *def, Cell *args)
{
    if (!take(p, '(')) {
        if (def->count) {
            fail(p, "Expected arguments");
        }
        return;
    }
    for (int i = 0; i < def->count; i++) {
        if ((i && !take(p, ',')) || peek(p) == ')') {
            fail(p, "Wrong argument count");
            return;
        }
        if (strchr(def->params[i], '$')) {
            string_expression(p, args[i].text);
        } else {
            args[i].number = expression(p);
        }
        if (p->error) {
            return;
        }
    }
    if (!take(p, ')')) {
        fail(p, "Wrong argument count");
    }
}

const Definition *call_routine(Parser *p, DefinitionKind kind)
{
    const Definition *def = definition(p, kind);
    if (!def) {
        return NULL;
    }
    if (level == ARG_LEVELS) {
        fail(p, "Arguments too deep");
        return NULL;
    }
    Cell *args = arguments[level++];
    read_arguments(p, def, args);
    level--;
    if (kind == PROCEDURE) {
        finished(p);
    }
    if (p->error) {
        return NULL;
    }
    enter_scope();
    for (int i = 0; i < def->count; i++) {
        Cell *cell = local_cell(p, def->params[i]);
        if (!cell) {
            leave_scope();
            return NULL;
        }
        if (strchr(def->params[i], '$')) {
            strcpy(cell->text, args[i].text);
        } else {
            cell->number = args[i].number;
        }
    }
    return def;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
