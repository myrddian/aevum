/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// expect: 0x2A
// cc: --no-auto-inline
// asm: PUT
// asm: PICK
// asm: SAVE
// asm: RESTORE

static volatile unsigned before;
static volatile unsigned after;

static unsigned identity(unsigned n)
{
    if (n == 1) {
        before = __builtin_rdctx(0);
    } else {
        after = __builtin_rdctx(0);
    }
    return n;
}

/* Calls on both sides must not prevent promotion or see a loop's register prefix. */
static unsigned fold(unsigned n)
{
    unsigned i;
    unsigned x = identity(1);

    for (i = 0; i < n; i++) {
        x = x * 3 + 1;
    }
    return x + identity(i);
}

static unsigned branches(unsigned n)
{
    unsigned i;
    unsigned sum = identity(0);

    for (i = 0; i < n; i++) {
        if (i == 5) {
            break;
        }
        if (i == 2) {
            continue;
        }
        sum += i;
    }
    return sum + identity(i);
}

static unsigned escaped(unsigned n)
{
    unsigned i;
    unsigned x = identity(1);
    unsigned *p = &x;
    volatile unsigned v = 0;

    for (i = 0; i < n; i++) {
        *p += i;
        v += x;
    }
    return x + v;
}

static unsigned calls(unsigned n)
{
    unsigned i;
    unsigned total = 0;

    for (i = 0; i < n; i++) {
        total += identity(identity(i) + 1);
    }
    return total;
}

int main(void)
{
    unsigned dsp = __builtin_rdctx(0);
    unsigned value = fold(4);

    /* The expression backend saves x and a count on DSP. SSA uses a
     * fixed caller frame slot instead. Neither may save the loop file. */
    if (value != 125 || before != dsp || (after != dsp && after != dsp - 8) || __builtin_rdctx(0) != dsp) {
        return 3;
    }
    if (fold(0) != 1 || branches(0) != 0 || branches(7) != 13) {
        return 1;
    }
    if (escaped(4) != 21 || calls(5) != 15) {
        return 2;
    }
    return 42;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
