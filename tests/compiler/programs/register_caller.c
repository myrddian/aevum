/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// expect: 0x2A
// cc: --no-auto-inline
// ssa-asm: CALLI
// asm: CALLI

/* Ninety-six calls each retain a value. Passing a growing caller prefix
 * to the next invocation would overflow the physical file. */
typedef unsigned (*Next)(unsigned);

static unsigned descend(unsigned n);
static Next volatile again = descend;
static unsigned calls;

static unsigned descend(unsigned n)
{
    unsigned ticket = n * 3 + 1;

    calls++;
    if (n == 0) {
        return 0;
    }
    return ticket + again(n - 1);
}

static unsigned combine(unsigned a, unsigned b, unsigned c)
{
    return a * 100 + b * 10 + c;
}

static unsigned nested(unsigned x)
{
    return x + combine(x + 1, combine(0, 0, x), x + 2);
}

int main(void)
{
    if (descend(96) != 14064 || calls != 97) {
        return 1;
    }
    if (nested(2) != 326) {
        return 2;
    }
    return 42;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
