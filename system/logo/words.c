/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "words.h"
#include "logo.h"

typedef struct {
    const char *name, *alias;
    int inputs;
} Entry;

static const Entry vocabulary[] = {{"", "", 0},
                                   {"MINUS", "", 1},
                                   {"ABS", "", 1},
                                   {"INT", "", 1},
                                   {"ROUND", "", 1},
                                   {"SQRT", "", 1},
                                   {"SIN", "", 1},
                                   {"COS", "", 1},
                                   {"ARCTAN", "", 1},
                                   {"RANDOM", "", 1},
                                   {"RERANDOM", "", 1},
                                   {"NOT", "", 1},
                                   {"NUMBER?", "", 1},
                                   {"WORD?", "", 1},
                                   {"LIST?", "", 1},
                                   {"EMPTY?", "", 1},
                                   {"NAME?", "", 1},
                                   {"PROCEDURE?", "", 1},
                                   {"DIFFERENCE", "", 2},
                                   {"QUOTIENT", "", 2},
                                   {"REMAINDER", "", 2},
                                   {"MODULO", "", 2},
                                   {"POWER", "", 2},
                                   {"EQUAL?", "", 2},
                                   {"LESS?", "", 2},
                                   {"GREATER?", "", 2},
                                   {"AND", "", 2},
                                   {"OR", "", 2},
                                   {"SUM", "", -2},
                                   {"PRODUCT", "", -2},
                                   {"TRUE", "", 0},
                                   {"FALSE", "", 0},
                                   {"FIRST", "", 1},
                                   {"LAST", "", 1},
                                   {"BUTFIRST", "BF", 1},
                                   {"BUTLAST", "BL", 1},
                                   {"COUNT", "", 1},
                                   {"REVERSE", "", 1},
                                   {"ITEM", "", 2},
                                   {"MEMBER?", "", 2},
                                   {"FPUT", "", 2},
                                   {"LPUT", "", 2},
                                   {"WORD", "", -2},
                                   {"LIST", "", -2},
                                   {"SENTENCE", "SE", -2},
                                   {"THING", "", 1},
                                   {"LOCAL", "", 1},
                                   {"OUTPUT", "OP", 1},
                                   {"MAKE", "", 2},
                                   {"LOCALMAKE", "", 2},
                                   {"STOP", "", 0},
                                   {"REPCOUNT", "", 0},
                                   {"PROCEDURES", "", 0},
                                   {"GLOBALS", "", 0},
                                   {"RUN", "", 1},
                                   {"RUNRESULT", "", 1},
                                   {"FOREVER", "", 1},
                                   {"TEXT", "", 1},
                                   {"REPEAT", "", 2},
                                   {"WHILE", "", 2},
                                   {"IF", "", 2},
                                   {"APPLY", "", 2},
                                   {"MAP", "", 2},
                                   {"FILTER", "", 2},
                                   {"FOREACH", "", 2},
                                   {"REDUCE", "", 2},
                                   {"IFELSE", "", 3},
                                   {"PRINT", "PR", -1},
                                   {"SHOW", "", -1},
                                   {"TYPE", "", -1},
                                   {"READWORD", "", 0},
                                   {"READLIST", "RL", 0},
                                   {"READCHAR", "", 0},
                                   {"KEYP?", "", 0},
                                   {"MOUSEPOS", "", 0},
                                   {"BUTTON?", "", 0},
                                   {"ASK", "", 1},
                                   {"WAIT", "", 1},
                                   {"PLAY", "", 1},
                                   {"SAVE", "", 1},
                                   {"LOAD", "", 1},
                                   {"PO", "", 1},
                                   {"TONE", "", 2},
                                   {"NOTE", "", 2},
                                   {"FORWARD", "FD", 1},
                                   {"BACK", "BK", 1},
                                   {"RIGHT", "RT", 1},
                                   {"LEFT", "LT", 1},
                                   {"SETHEADING", "SETH", 1},
                                   {"SETX", "", 1},
                                   {"SETY", "", 1},
                                   {"SETPOS", "", 1},
                                   {"SETXY", "", 2},
                                   {"HOME", "", 0},
                                   {"POS", "", 0},
                                   {"XCOR", "", 0},
                                   {"YCOR", "", 0},
                                   {"HEADING", "", 0},
                                   {"PENUP", "PU", 0},
                                   {"PENDOWN", "PD", 0},
                                   {"PENERASE", "PE", 0},
                                   {"PENDOWN?", "", 0},
                                   {"SETPENCOLOR", "SETPC", 1},
                                   {"SETPENSIZE", "", 1},
                                   {"SETBACKGROUND", "SETBG", 1},
                                   {"PENCOLOR", "", 0},
                                   {"PENSIZE", "", 0},
                                   {"BACKGROUND", "", 0},
                                   {"SHOWTURTLE", "ST", 0},
                                   {"HIDETURTLE", "HT", 0},
                                   {"SHOWN?", "", 0},
                                   {"CLEAN", "", 0},
                                   {"CLEARSCREEN", "CS", 0},
                                   {"WRAP", "", 0},
                                   {"FENCE", "", 0},
                                   {"WINDOW", "", 0},
                                   {"LABEL", "", 1},
                                   {"=", "", 2},
                                   {"<>", "", 2},
                                   {"<", "", 2},
                                   {">", "", 2},
                                   {"<=", "", 2},
                                   {">=", "", 2},
                                   {"+", "", 2},
                                   {"-", "", 2},
                                   {"*", "", 2},
                                   {"/", "", 2}};

/* A direct bucket for each initial keeps the common FD and RT calls short. */
int primitive(const char *s)
{
    static int head[256], next[2 * L_END];
    if (!*s) {
        return 0;
    }
    if (!head['F']) {
        for (int i = 1; i < L_END; i++) {
            const Entry *e = &vocabulary[i];
            int key = *e->name;
            next[i] = head[key];
            head[key] = i;
            if (*e->alias) {
                key = *e->alias;
                next[i + L_END] = head[key];
                head[key] = i + L_END;
            }
        }
    }
    for (int i = head[upper((uint8_t)*s)]; i; i = next[i]) {
        int op = i % L_END;
        const Entry *e = &vocabulary[op];
        if (same(s, i < L_END ? e->name : e->alias)) {
            return op;
        }
    }
    return 0;
}

int arity(int op)
{
    int n = vocabulary[op].inputs;
    return n < 0 ? -n : n;
}

bool variadic(int op)
{
    return vocabulary[op].inputs < 0;
}

const char *spelling(int op)
{
    return vocabulary[op].name;
}

int precedence(Value v)
{
    const char *s = text_of(v);
    if (!*s || !strchr("=<>+-*/", *s)) {
        return 0;
    }
    int op = primitive(s);
    if (op < L_EQ) {
        return 0;
    }
    if (op < L_ADD) {
        return 1;
    }
    return op < L_MUL ? 2 : 3;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
