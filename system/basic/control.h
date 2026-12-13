/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_BASIC_CONTROL_H
#define CONS32_BASIC_CONTROL_H

#include "basic.h"

typedef enum { FOR_LOOP, WHILE_LOOP, REPEAT_LOOP, SUB_CALL, PROC_CALL, FN_CALL } FrameKind;

typedef struct {
    FrameKind kind;
    Position resume;
    Cell *var;
    int limit;
    int step;
} Frame;

extern Frame frames[MAX_FRAMES];
extern int depth;
extern Position pc;

Frame *push_frame(Parser *p, FrameKind kind);
void leave_loops(void);
bool loop_statement(Parser *p, Position current);
void step_statement(Parser *p, char *text);
void return_value(Parser *p);
bool in_function(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
