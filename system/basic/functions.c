/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "control.h"

#include <stddef.h>

// FN is synchronous inside an expression. Bound native recursion independently
// of the iterative BASIC control stack and keep statement buffers off the task stack.
#define MAX_FUNCTIONS 10
typedef struct {
    char text[MAX_TEXT + 1];
    int result;
    bool done;
} Evaluation;

static Evaluation evaluations[MAX_FUNCTIONS];
static int active;

bool in_function(void)
{
    return active != 0;
}

void return_value(Parser *p)
{
    leave_loops();
    if (!active || !depth || frames[depth - 1].kind != FN_CALL) {
        fail(p, "Unexpected function result");
        return;
    }
    Evaluation *ev = &evaluations[active - 1];
    ev->result = expression(p);
    ev->done = finished(p);
}

static int evaluate(Parser *p, const Definition *def)
{
    Evaluation *ev = &evaluations[active - 1];
    ev->done = false;
    ev->result = 0;
    Parser inner = {def->formula, NULL};
    if (def->formula) {
        return_value(&inner);
    } else {
        pc.line = def->line + 1;
        pc.offset = 0;
        while (!ev->done && !inner.error) {
            if (pc.line >= program.count) {
                fail(&inner, "Missing function result");
                break;
            }
            step_statement(&inner, ev->text);
        }
    }
    if (inner.error) {
        fail(p, inner.error);
    }
    return ev->result;
}

int function_value(Parser *p)
{
    if (active == MAX_FUNCTIONS || depth == MAX_FRAMES) {
        fail(p, "Function stack full");
        return 0;
    }
    active++;
    int result = 0;
    const Definition *def = call_routine(p, FUNCTION);
    if (def) {
        int base = depth;
        Frame *frame = push_frame(p, FN_CALL);
        result = evaluate(p, def);
        // A failed nested call may have left loops and procedures on the stack.
        pc = frame->resume;
        while (depth > base) {
            FrameKind kind = frames[--depth].kind;
            if (kind == PROC_CALL || kind == FN_CALL) {
                leave_scope();
            }
        }
    }
    active--;
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
