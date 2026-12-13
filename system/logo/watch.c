/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "logo.h"
#include "words.h"

/* A watch must never allocate Logo cells, run code, or turn a long value
 * into an interpreter error. Stop traversing as soon as the column fills. */
static int show(Value v, char *out, int left)
{
    if (left < 1) {
        return -1;
    }
    if (!list(v)) {
        const char *s = v ? text_of(v) : "(not set)";
        if (!*s) {
            s = "(empty)";
        }
        int i = 0;
        while (s[i] && i < left) {
            out[i] = s[i] < 32 ? ' ' : s[i];
            i++;
        }
        return s[i] ? -1 : i;
    }
    out[0] = '[';
    int used = 1;
    while (v > NIL) {
        int n = show(first(v), out + used, left - used);
        if (n < 0 || used + n >= left) {
            return -1;
        }
        used += n;
        v = rest(v);
        if (v > NIL) {
            out[used++] = ' ';
        }
    }
    if (used == left) {
        return -1;
    }
    out[used++] = ']';
    return used;
}

void preview_value(char *out, int capacity, Value v)
{
    if (capacity < 4) {
        return;
    }
    int n = show(v, out, capacity - 1);
    if (n < 0) {
        strcpy(out + capacity - 4, "...");
    } else {
        out[n] = 0;
    }
}

/* Walk the live continuations, so returning from an inner loop immediately
 * restores the enclosing counter. An input is local to its procedure. */
int watch_context(char *name, int capacity, int *iteration, int *count)
{
    int calls = 0;
    *iteration = 0;
    *count = 0;
    name[0] = 0;
    for (int i = vm.depth - 1; i >= 0; i--) {
        Frame *f = &vm.stack[i];
        if (f->kind == USER) {
            if (!calls) {
                copy_text(name, text_of(f->name), capacity);
            }
            calls++;
        }
        if (f->kind == LOOP && f->op == L_REPEAT && !*count) {
            *iteration = f->index;
            *count = f->need;
        }
    }
    return calls;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
