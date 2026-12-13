/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "logo.h"
#include "words.h"

static int root(int a)
{
    if (a < 0) {
        fail("A square root needs a positive number or zero.");
        return 0;
    }
    if (!a) {
        return 0;
    }
    int x = a > UNIT ? a : UNIT;
    for (int i = 0; i < 24; i++) {
        int y = times_ratio(a, UNIT, x);
        if (y >= x) {
            break;
        }
        x = (x + y) / 2;
    }
    return x;
}

static int power(int x, int exp)
{
    if (exp < 0) {
        x = times_ratio(UNIT, UNIT, x);
        exp = -exp;
    }
    int y = UNIT;
    while (exp) {
        if (exp & 1) {
            y = times_ratio(y, x, UNIT);
        }
        exp /= 2;
        if (exp) {
            x = times_ratio(x, x, UNIT);
        }
    }
    return y;
}

static int random_number(int n)
{
    if (n <= 0) {
        fail("RANDOM needs a positive whole number.");
        return 0;
    }
    uint32_t x = world->seed;
    do {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
    } while (x > 0xffffffffu - 0xffffffffu % n);
    world->seed = x;
    return (x - 1) % n * UNIT;
}

static Value predicate(int op, Value a, Value b)
{
    int n;
    switch (op) {
    case L_TRUE:
        return logical(true);
    case L_FALSE:
        return logical(false);
    case L_NOT:
        return logical(!truth(a));
    case L_AND:
        return logical((int)truth(a) & (int)truth(b));
    case L_OR:
        return logical((int)truth(a) | (int)truth(b));
    case L_NUMBERPRED:
        return logical(decimal(text_of(a), &n));
    case L_WORDPRED:
        return logical(!list(a));
    case L_LISTPRED:
        return logical(list(a));
    case L_EMPTYPRED:
        return logical(!length_of(a));
    case L_NAMEPRED:
        n = variable(text_of(a));
        return logical(n >= 0 && world->vars[n].value);
    case L_PROCEDUREPRED:
        return logical(primitive(text_of(a)) || find_proc(a) >= 0);
    case L_EQUALPRED:
    case L_EQ:
        return logical(equal(a, b));
    case L_NE:
        return logical(!equal(a, b));
    case L_LESSPRED:
    case L_LT:
        return logical(number(a) < number(b));
    case L_GREATERPRED:
    case L_GT:
        return logical(number(a) > number(b));
    case L_LE:
        return logical(number(a) <= number(b));
    case L_GE:
        return logical(number(a) >= number(b));
    }
    return 0;
}

static Value unary(int op, Value a, int n)
{
    switch (op) {
    case L_MINUS:
        n = -n;
        break;
    case L_ABS:
        if (n < 0) {
            n = -n;
        }
        break;
    case L_INT:
        n = n / UNIT * UNIT;
        break;
    case L_ROUND:
        n = times_ratio(pixel(n), UNIT, 1);
        break;
    case L_SQRT:
        n = root(n);
        break;
    case L_SIN:
        n = pixel(sine(n));
        break;
    case L_COS:
        n = pixel(sine(wrap(n, 360000) + 90000));
        break;
    case L_ARCTAN:
        n = angle_of(n);
        break;
    case L_RANDOM:
        n = random_number(integer(a));
        break;
    case L_RERANDOM:
        n = integer(a);
        if (!vm.error[0]) {
            world->seed = n ? n : 1;
        }
        return 0;
    }
    return numeric(n);
}

Value calculate(Frame *f)
{
    int op = f->op;
    Value a = f->arg[0], b = f->arg[1];
    Value value = predicate(op, a, b);
    if (value) {
        return value;
    }
    int n = number(a);
    if (op <= L_RERANDOM) {
        return unary(op, a, n);
    }
    switch (op) {
    case L_DIFFERENCE:
    case L_SUB:
        n = plus(n, -number(b));
        break;
    case L_QUOTIENT:
    case L_DIV:
        n = times_ratio(n, UNIT, number(b));
        break;
    case L_POWER:
        n = power(n, integer(b));
        break;
    case L_REMAINDER:
    case L_MODULO: {
        int d = integer(b);
        if (!d) {
            fail("I cannot divide by zero.");
            break;
        }
        n = integer(a) % d;
        if (op == L_MODULO && n && ((n < 0) != (d < 0))) {
            n += d;
        }
        n *= UNIT;
        break;
    }
    default:
        for (int i = 1; i < f->count; i++) {
            int x = number(f->arg[i]);
            n = op == L_SUM || op == L_ADD ? plus(n, x) : times_ratio(n, x, UNIT);
        }
    }
    return numeric(n);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
