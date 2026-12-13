/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "control.h"

#include <string.h>

void leave_loops(void)
{
    while (depth && (frames[depth - 1].kind == FOR_LOOP || frames[depth - 1].kind == WHILE_LOOP ||
                     frames[depth - 1].kind == REPEAT_LOOP)) {
        depth--;
    }
}

static void after_loop(Parser *p, Position *after, const char *begin, const char *end)
{
    int nesting = 1;
    while (nesting && after->line < program.count) {
        char text[MAX_TEXT + 1];
        fetch(after, text);
        Parser scan = {text, NULL};
        if (keyword(&scan, begin)) {
            nesting++;
        } else if (keyword(&scan, end) || (!strcmp(end, "WEND") && keyword(&scan, "ENDWHILE"))) {
            nesting--;
        }
    }
    if (nesting) {
        if (!strcmp(begin, "FOR")) {
            fail(p, "FOR without NEXT");
        } else {
            fail(p, "Missing loop end");
        }
    }
}

static Cell *counter(Parser *p)
{
    if (string_start(p)) {
        fail(p, "Expected numeric counter");
        return NULL;
    }
    return reference(p);
}

static void start_loop(Parser *p)
{
    Cell *var = counter(p);
    if (!take(p, '=')) {
        fail(p, "Expected =");
        return;
    }
    int start = expression(p);
    if (!keyword(p, "TO")) {
        fail(p, "Expected TO");
        return;
    }
    int limit = expression(p);
    int step = keyword(p, "STEP") ? expression(p) : 1;
    if (!step) {
        fail(p, "Zero STEP");
    }
    if (!finished(p)) {
        return;
    }
    Position after = pc;
    after_loop(p, &after, "FOR", "NEXT");
    if (p->error) {
        return;
    }
    if (step > 0 ? start > limit : start < limit) {
        var->number = start;
        pc = after;
    } else {
        Frame *loop = push_frame(p, FOR_LOOP);
        if (!loop) {
            return;
        }
        var->number = start;
        loop->var = var;
        loop->limit = limit;
        loop->step = step;
    }
}

static void next_loop(Parser *p)
{
    if (!depth || frames[depth - 1].kind != FOR_LOOP) {
        fail(p, "NEXT without FOR");
        return;
    }
    Frame *loop = &frames[depth - 1];
    if (peek(p) && counter(p) != loop->var) {
        fail(p, "Wrong NEXT variable");
    }
    if (!finished(p)) {
        return;
    }
    int old = loop->var->number;
    int step = loop->step;
    int value = (int)((unsigned)old + (unsigned)step);
    loop->var->number = value;
    bool more =
        step > 0 ? value > old && value <= loop->limit : value < old && value >= loop->limit;
    if (more) {
        pc = loop->resume;
    } else {
        depth--;
    }
}

static void while_loop(Parser *p, Position current)
{
    int test = condition(p);
    if (!finished(p)) {
        return;
    }
    Position after = pc;
    after_loop(p, &after, "WHILE", "WEND");
    if (p->error) {
        return;
    }
    if (test) {
        Frame *loop = push_frame(p, WHILE_LOOP);
        if (loop) {
            loop->resume = current;
        }
    } else {
        pc = after;
    }
}

bool loop_statement(Parser *p, Position current)
{
    if (keyword(p, "FOR")) {
        start_loop(p);
    } else if (keyword(p, "NEXT")) {
        next_loop(p);
    } else if (keyword(p, "WHILE")) {
        while_loop(p, current);
    } else if (keyword(p, "WEND") || keyword(p, "ENDWHILE")) {
        if (!depth || frames[depth - 1].kind != WHILE_LOOP) {
            fail(p, "WEND without WHILE");
        } else if (finished(p)) {
            pc = frames[--depth].resume;
        }
    } else if (keyword(p, "REPEAT")) {
        Position after = pc;
        after_loop(p, &after, "REPEAT", "UNTIL");
        if (finished(p)) {
            push_frame(p, REPEAT_LOOP);
        }
    } else if (keyword(p, "UNTIL")) {
        if (!depth || frames[depth - 1].kind != REPEAT_LOOP) {
            fail(p, "UNTIL without REPEAT");
        } else {
            int test = condition(p);
            if (finished(p)) {
                if (test) {
                    depth--;
                } else {
                    pc = frames[depth - 1].resume;
                }
            }
        }
    } else {
        return false;
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
