/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "media.h"

#include <limits.h>
#include <stddef.h>

void fail(Parser *p, const char *message)
{
    if (!p->error) {
        p->error = message;
    }
}

char peek(Parser *p)
{
    while (*p->at == ' ' || *p->at == '\t') {
        p->at++;
    }
    return *p->at;
}

bool take(Parser *p, char token)
{
    if (peek(p) != token) {
        return false;
    }
    p->at++;
    return true;
}

char upper(char c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

bool letter(char c)
{
    return upper(c) >= 'A' && upper(c) <= 'Z';
}

bool digit(char c)
{
    return c >= '0' && c <= '9';
}

bool keyword(Parser *p, const char *word)
{
    peek(p);
    const char *s = p->at;
    while (*word) {
        if (upper(*s) != *word) {
            return false;
        }
        s++;
        word++;
    }
    if (letter(*s) || digit(*s) || *s == '_' || *s == '$') {
        return false;
    }
    p->at = s;
    return true;
}

bool finished(Parser *p)
{
    if (peek(p)) {
        fail(p, "Unexpected text");
    }
    return !p->error;
}

static uint32_t decimal(Parser *p, uint32_t limit)
{
    uint32_t value = 0;
    while (digit(*p->at)) {
        unsigned d = *p->at++ - '0';
        if (value > (limit - d) / 10) {
            fail(p, "Number out of range");
            return 0;
        }
        value = value * 10 + d;
    }
    return value;
}

int line_number(Parser *p)
{
    peek(p);
    int n = decimal(p, MAX_NUMBER);
    if (!n) {
        fail(p, "Expected line number 1-65535");
    }
    return n;
}

static unsigned state = 1;
static int previous;

void seed_random(unsigned seed)
{
    state = seed ? seed : 1;
    previous = 0;
}

static int draw(Parser *p, int sides)
{
    if (sides < 0) {
        fail(p, "Negative RND limit");
    }
    if (p->error || !sides) {
        return previous;
    }
    // Xorshift32. Discard the incomplete group to give every face equal weight.
    unsigned limit = UINT_MAX - UINT_MAX % (unsigned)sides;
    do {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
    } while (state > limit);
    previous = 1 + (int)((state - 1) % (unsigned)sides);
    return previous;
}

static int sum(Parser *p);

static int group_value(Parser *p, int kind)
{
    // Count open groups across calls too. An FN can itself open more
    // parentheses or evaluate an array subscript on the same native stack.
    static int groups;
    if (groups >= 16) {
        fail(p, "Expression too deep");
        return 0;
    }
    if (!take(p, '(')) {
        fail(p, "Expected (");
        return 0;
    }
    groups++;
    int n = kind == GROUP ? sum(p) : media_value(p, kind);
    groups--;
    if (!take(p, ')')) {
        fail(p, "Expected )");
    }
    return n;
}

int argument(Parser *p)
{
    return group_value(p, GROUP);
}

int literal(Parser *p)
{
    bool negative = take(p, '-');
    if (!negative) {
        take(p, '+');
    }
    if (!digit(peek(p))) {
        fail(p, "Expected integer");
        return 0;
    }
    unsigned n = decimal(p, negative ? 2147483648u : INT_MAX);
    return negative ? (int)(0u - n) : (int)n;
}

static int factor(Parser *p)
{
    bool negative = false;
    while (peek(p) == '+' || *p->at == '-') {
        if (*p->at++ == '-') {
            negative = !negative;
        }
    }
    int value = 0;
    int kind;
    if (peek(p) == '(') {
        value = argument(p);
    } else if (digit(*p->at)) {
        value = (int)decimal(p, negative ? 2147483648u : INT_MAX);
    } else if (keyword(p, "FN")) {
        value = function_value(p);
    } else if (keyword(p, "RND")) {
        value = draw(p, argument(p));
    } else if ((kind = media_function(p)) != GROUP) {
        value = group_value(p, kind);
    } else if (string_start(p)) {
        fail(p, "Expected number");
    } else if (letter(*p->at)) {
        Cell *cell = reference(p);
        if (cell) {
            value = cell->number;
        }
    } else {
        fail(p, "Expected expression");
    }
    return negative ? (int)(0u - (unsigned)value) : value;
}

static int product(Parser *p)
{
    int value = factor(p);
    while (!p->error) {
        char op = peek(p);
        if (op == '*' || op == '/' || op == '%') {
            p->at++;
        } else if (keyword(p, "MOD")) {
            op = '%';
        } else {
            break;
        }
        int rhs = factor(p);
        if (op == '*') {
            value = (int)((unsigned)value * (unsigned)rhs);
        } else if (rhs == 0) {
            fail(p, "Division by zero");
        } else if (value == INT_MIN && rhs == -1) {
            value = op == '/' ? INT_MIN : 0;
        } else {
            value = op == '/' ? value / rhs : value % rhs;
        }
    }
    return value;
}

static int sum(Parser *p)
{
    unsigned value = product(p);
    while (!p->error && (peek(p) == '+' || *p->at == '-')) {
        char op = *p->at++;
        unsigned rhs = product(p);
        value = op == '+' ? value + rhs : value - rhs;
    }
    return (int)value;
}

int expression(Parser *p)
{
    int lhs = sum(p);
    if (take(p, '=')) {
        return lhs == sum(p);
    }
    if (take(p, '<')) {
        if (take(p, '>')) {
            return lhs != sum(p);
        }
        if (take(p, '=')) {
            return lhs <= sum(p);
        }
        return lhs < sum(p);
    }
    if (take(p, '>')) {
        if (take(p, '=')) {
            return lhs >= sum(p);
        }
        return lhs > sum(p);
    }
    return lhs;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
