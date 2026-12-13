/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "control.h"
#include "media.h"

#include <cons32.h>
#include <string.h>

Frame frames[MAX_FRAMES];
int depth;
Position pc;
static bool paused;
static int fault_line;

static void unwind(void)
{
    depth = 0;
    clear_scopes();
    paused = false;
}

void changed(void)
{
    media_stop(false);
    unwind();
    invalidate_index();
    pc.line = 0;
    pc.offset = 0;
    restore_data(0);
}

void reset(void)
{
    changed();
    clear_values();
}

Frame *push_frame(Parser *p, FrameKind kind)
{
    if (depth == MAX_FRAMES) {
        fail(p, "Stack full");
        return NULL;
    }
    Frame *frame = &frames[depth++];
    frame->kind = kind;
    frame->resume = pc;
    return frame;
}

int target_line(Parser *p)
{
    if (take(p, '@')) {
        const Definition *label = definition(p, LABEL);
        return label ? label->line : 0;
    }
    int number = line_number(p);
    int target = locate(&program, number);
    if (target == program.count || program.lines[target].number != number) {
        fail(p, "No such line");
    }
    return target;
}

static void jump(Parser *p, bool call)
{
    int target = target_line(p);
    if (!finished(p) || (call && !push_frame(p, SUB_CALL))) {
        return;
    }
    pc.line = target;
    pc.offset = 0;
}

static void procedure(Parser *p)
{
    if (depth == MAX_FRAMES) {
        fail(p, "Stack full");
        return;
    }
    const Definition *def = call_routine(p, PROCEDURE);
    if (def) {
        push_frame(p, PROC_CALL);
        pc.line = def->line + 1;
        pc.offset = 0;
    }
}

static void return_to_caller(Parser *p, FrameKind kind)
{
    if (kind == PROC_CALL) {
        leave_loops();
    }
    if (!depth || frames[depth - 1].kind != kind) {
        fail(p, kind == PROC_CALL ? "Unmatched ENDPROC" : "RETURN without GOSUB");
    } else if (finished(p)) {
        pc = frames[--depth].resume;
        if (kind == PROC_CALL) {
            leave_scope();
        }
    }
}

static void control(Parser *p, Position current, bool conditional)
{
    if (keyword(p, "GOTO") || (conditional && (digit(peek(p)) || *p->at == '@'))) {
        jump(p, false);
    } else if (keyword(p, "GOSUB")) {
        jump(p, true);
    } else if (keyword(p, "RETURN")) {
        if (peek(p) && in_function()) {
            return_value(p);
        } else {
            return_to_caller(p, SUB_CALL);
        }
    } else if (take(p, '=')) {
        return_value(p);
    } else if (keyword(p, "PROC")) {
        procedure(p);
    } else if (keyword(p, "ENDPROC")) {
        return_to_caller(p, PROC_CALL);
    } else if (keyword(p, "ENDFN")) {
        fail(p, "Missing function result");
    } else if (keyword(p, "LOCAL")) {
        locals(p);
    } else if (keyword(p, "DEF")) {
        int after = skip_definition(current.line);
        if (after < 0 || current.offset) {
            fail(p, "DEF needs its own line");
        } else {
            pc.line = after;
            pc.offset = 0;
        }
    } else if (take(p, '@')) {
        if (current.offset || !definition(p, LABEL)) {
            fail(p, "Expected label at start of line");
        }
        finished(p);
    } else if (keyword(p, "END")) {
        if (finished(p)) {
            pc.line = program.count;
        }
    } else if (keyword(p, "STOP")) {
        if (in_function()) {
            fail(p, "Cannot STOP inside FN");
        } else {
            paused = finished(p);
        }
    } else if (conditional || !loop_statement(p, current)) {
        simple_statement(p);
    }
}

static bool enabled(Parser *p, bool *conditional)
{
    *conditional = keyword(p, "IF");
    if (!*conditional) {
        return true;
    }
    int test = condition(p);
    if (!keyword(p, "THEN") || !peek(p)) {
        fail(p, "Expected THEN and a statement");
    }
    return test && !p->error;
}

static bool execute(void);

static bool direct_proc(Parser *p)
{
    if (paused) {
        fail(p, "Program paused");
        return false;
    }
    pc.line = program.count;
    pc.offset = 0;
    procedure(p);
    return !p->error && execute() && !paused;
}

void immediate(Parser *p)
{
    while (*p->at && !p->error) {
        char text[MAX_INPUT + 1];
        p->at = split_statement(p->at, text);
        Parser part = {text, NULL};
        bool conditional;
        if (!enabled(&part, &conditional)) {
            p->error = part.error;
            return;
        }
        if (keyword(&part, "PROC")) {
            if (!direct_proc(&part)) {
                p->error = part.error;
                return;
            }
        } else {
            simple_statement(&part);
        }
        p->error = part.error;
    }
}

void step_statement(Parser *p, char *text)
{
    Position current = pc;
    sound_update(p);
    if (!p->error && interrupted()) {
        fail(p, "Break");
    } else if (!p->error) {
        fetch(&pc, text);
        p->at = text;
        bool conditional;
        if (enabled(p, &conditional)) {
            control(p, current, conditional);
        } else {
            pc.line = current.line + 1;
            pc.offset = 0;
        }
    }
    if (p->error) {
        pc = current;
        if (!fault_line) {
            fault_line = program.lines[current.line].number;
        }
    }
}

static bool execute(void)
{
    Parser setup = {"", NULL};
    media_start(&setup);
    if (setup.error) {
        media_stop(false);
        unwind();
        Print("? %s\n", setup.error);
        return false;
    }
    while (pc.line < program.count) {
        int number = program.lines[pc.line].number;
        char text[MAX_TEXT + 1];
        Parser p = {text, NULL};
        fault_line = 0;
        step_statement(&p, text);
        if (p.error) {
            if (strcmp(p.error, "Break") == 0) {
                paused = true;
            } else {
                unwind();
            }
            media_stop(paused);
            Print("? %s in %d\n", p.error, fault_line);
            return false;
        }
        if (paused) {
            media_stop(true);
            Print("Stopped in %d\n", number);
            return true;
        }
    }
    media_stop(false);
    unwind();
    return true;
}

bool run(void)
{
    reset();
    Parser p = {"", NULL};
    int line;
    if (!index_program(&p, &line)) {
        Print("? %s in %d\n", p.error, program.lines[line].number);
        return false;
    }
    return execute();
}

void resume(Parser *p)
{
    if (!paused) {
        fail(p, "Cannot continue");
    } else if (finished(p)) {
        paused = false;
        execute();
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
