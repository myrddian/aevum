/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// expect: 0x600D
// Each call boundary has at most 64 private operands. The data pointer only moves when
// there is an explicit save, even across recursion, variadic calls and record helpers.
#include <stdarg.h>

#define TEN 1, 2, 3, 4, 5, 6, 7, 8, 9, 10
#define NEST(x) x + (x + (x + (x + (x + (x + (x + (x + (x + (x + (
#define END_NEST ))))))))))

typedef struct Large {
    int words[100];
} Large;

static int sum(int n, ...)
{
    int total = 0;
    va_list args;

    va_start(args, n);
    while (n--) {
        total += va_arg(args, int);
    }
    va_end(args);
    return total;
}

static int recurse(int n)
{
    return n ? n + recurse(n - 1) : 0;
}

static int nested(int x)
{
    return NEST(x) NEST(x) NEST(x) NEST(x) NEST(x) NEST(x) NEST(x) x
           END_NEST END_NEST END_NEST END_NEST END_NEST END_NEST END_NEST;
}

static Large modify(Large value, int increment)
{
    value.words[99] += increment;
    return value;
}

int main(void)
{
    int (*volatile indirect)(int) = recurse;
    Large original = {0};
    Large result;
    unsigned dsp = __builtin_rdctx(0);

    original.words[99] = 9;
    if (sum(80, TEN, TEN, TEN, TEN, TEN, TEN, TEN, TEN) != 440) {
        return 1;
    }
    if (indirect(200) != 20100 || nested(7) != 497) {
        return 2;
    }
    result = modify(original, sum(2, 4, recurse(10)));
    if (result.words[99] != 68 || original.words[99] != 9) {
        return 3;
    }
    if (__builtin_rdctx(0) != dsp) {
        return 4;
    }
    return 0x600D;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
