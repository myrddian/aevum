/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// expect: 0x2A
// cc: --no-auto-inline
// with: units/register_forward.c
// asm: CALL middle
// asm: CALL later
// ssa-asm-seq: outer: | ENTER 8 | DUP | STL -8 | CALL middle | LDL -8
// ssa-asm-seq: middle: | ENTER 8 | DUP | STL -8 | CALL later | LDL -8

/* Both callers retain x across a real call. First declarations put both
 * before their direct callees, with the leaf in another translation unit. */
unsigned outer(unsigned x);
unsigned middle(unsigned x);
unsigned later(unsigned x);

unsigned outer(unsigned x)
{
    return x + middle(x);
}

unsigned middle(unsigned x)
{
    return x + later(x);
}

int main(void)
{
    return outer(13);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
