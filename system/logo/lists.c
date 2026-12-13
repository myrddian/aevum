/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "logo.h"
#include "words.h"

static char buffer[4096];

bool equal(Value a, Value b)
{
    Value left[64], right[64];
    int depth = 0;
    for (;;) {
        if (list(a) != list(b)) {
            return false;
        }
        if (!list(a)) {
            int x, y;
            if (decimal(text_of(a), &x) && decimal(text_of(b), &y)) {
                if (x != y) {
                    return false;
                }
            } else if (!same(text_of(a), text_of(b))) {
                return false;
            }
        } else if (a != b) {
            if (a == NIL || b == NIL) {
                return false;
            }
            if (depth == 64) {
                fail("Lists nested too deeply.");
                return false;
            }
            left[depth] = rest(a);
            right[depth++] = rest(b);
            a = first(a);
            b = first(b);
            continue;
        }
        if (!depth) {
            return true;
        }
        a = left[--depth];
        b = right[depth];
    }
}

static void write_part(int *used, const char *s)
{
    int size = strlen(s);
    if (*used + size >= (int)sizeof buffer) {
        fail("That word or output is too long.");
        return;
    }
    memcpy(buffer + *used, s, size);
    *used += size;
    buffer[*used] = 0;
}

const char *display(Value v, bool brackets)
{
    Value next[64];
    int depth = 0, used = 0;
    buffer[0] = 0;
    for (;;) {
        if (list(v)) {
            if (depth || brackets) {
                write_part(&used, "[");
            }
            if (depth == 64) {
                fail("Lists nested too deeply.");
                return "";
            }
            next[depth++] = v;
        } else {
            write_part(&used, text_of(v));
        }
        while (depth && next[depth - 1] <= NIL) {
            depth--;
            if (depth || brackets) {
                write_part(&used, "]");
            }
        }
        if (!depth || vm.error[0]) {
            break;
        }
        if (used && buffer[used - 1] != '[') {
            write_part(&used, " ");
        }
        v = first(next[depth - 1]);
        next[depth - 1] = rest(next[depth - 1]);
    }
    return buffer;
}

static Value combine(Frame *f)
{
    Value head = NIL, tail = 0;
    int used = 0;
    buffer[0] = 0;
    for (int i = 0; i < f->count; i++) {
        Value a = f->arg[i];
        if (f->op == L_WORD) {
            if (list(a)) {
                fail("WORD needs words.");
                return 0;
            }
            write_part(&used, text_of(a));
        } else if (f->op == L_SENTENCE && list(a)) {
            while (a > NIL) {
                append(&head, &tail, first(a));
                a = rest(a);
            }
        } else {
            append(&head, &tail, a);
        }
    }
    return f->op == L_WORD ? word(buffer) : head;
}

static Value slice(Value a, int start, int count, bool reverse)
{
    if (!list(a)) {
        const char *s = text_of(a) + start;
        if (count >= (int)sizeof buffer) {
            fail("Word too long.");
            return 0;
        }
        for (int i = 0; i < count; i++) {
            buffer[i] = s[reverse ? count - i - 1 : i];
        }
        buffer[count] = 0;
        return word(buffer);
    }
    while (start--) {
        a = rest(a);
    }
    Value head = NIL, tail = 0;
    while (count--) {
        if (reverse) {
            head = pair(first(a), head);
        } else {
            append(&head, &tail, first(a));
        }
        a = rest(a);
    }
    return head;
}

static Value at(Value v, int index)
{
    if (!list(v)) {
        return slice(v, index, 1, false);
    }
    while (index--) {
        v = rest(v);
    }
    return first(v);
}

static Value member(Value a, Value b)
{
    if (list(b)) {
        while (b > NIL) {
            if (equal(a, first(b))) {
                return logical(true);
            }
            b = rest(b);
        }
    } else if (!list(a) && length_of(a) == 1) {
        for (const char *s = text_of(b); *s; s++) {
            if (upper(*s) == upper(*text_of(a))) {
                return logical(true);
            }
        }
    }
    return logical(false);
}

static Value sequence(Frame *f)
{
    Value a = f->arg[0], b = f->arg[1];
    int op = f->op;
    if (op >= L_WORD) {
        return combine(f);
    }
    if (op == L_MEMBERPRED) {
        return member(a, b);
    }
    if (op == L_FPUT || op == L_LPUT) {
        if (!list(b)) {
            fail("Give me a list as the second input.");
            return 0;
        }
        if (op == L_FPUT) {
            return pair(a, b);
        }
        Value head = NIL, tail = 0;
        while (b > NIL) {
            append(&head, &tail, first(b));
            b = rest(b);
        }
        append(&head, &tail, a);
        return head;
    }
    if (op == L_ITEM) {
        int index = integer(a);
        if (index < 1 || index > length_of(b)) {
            fail("That item is out of reach.");
            return 0;
        }
        return at(b, index - 1);
    }
    int n = length_of(a);
    if (op == L_COUNT) {
        return numeric(n * UNIT);
    }
    if (op == L_REVERSE) {
        return slice(a, 0, n, true);
    }
    if (!n) {
        fail("Give me a nonempty word or list.");
        return 0;
    }
    if (op == L_FIRST || op == L_LAST) {
        return at(a, op == L_LAST ? n - 1 : 0);
    }
    if (op == L_BUTFIRST && list(a)) {
        return rest(a);
    }
    return slice(a, op == L_BUTFIRST, n - 1, false);
}

void sequence_op(Frame *f)
{
    finish(sequence(f));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
