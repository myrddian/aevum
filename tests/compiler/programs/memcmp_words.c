/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// expect: 0x0
// memcmp's word path (compiler/runtime/string.c): aligned buffers pass equal words a word at a
// time, and the first word that differs and the 1 to 3 byte tail are decided byte by byte, as
// unsigned bytes. Each failed check returns its own number, so 0 means every one passed.
#include <string.h>

static unsigned a_words[8];
static unsigned b_words[8];

/* Sets both buffers to the same bytes 1, 2, 3, ... */
static void fill(void)
{
    unsigned char *a = (unsigned char *)a_words;
    unsigned char *b = (unsigned char *)b_words;

    for (int i = 0; i < 32; i++) {
        a[i] = (unsigned char)(i + 1);
        b[i] = (unsigned char)(i + 1);
    }
}

static int sign(int v)
{
    return v < 0 ? -1 : v > 0 ? 1 : 0;
}

/* The sign of memcmp after byte at of a is set to x, at an offset off into both buffers. */
static int differ(int at, unsigned char x, int off, int n)
{
    unsigned char *a = (unsigned char *)a_words;
    unsigned char *b = (unsigned char *)b_words;

    fill();
    a[at] = x;
    return sign(memcmp(a + off, b + off, (size_t)n));
}

static int checks(void)
{
    fill();
    if (memcmp(a_words, b_words, 32) != 0 || memcmp(a_words, b_words, 31) != 0) {
        return 1; /* equal, whole words and with a 3 byte tail */
    }
    if (differ(13, 0xff, 0, 32) != 1 || differ(13, 0, 0, 32) != -1) {
        return 2; /* the first difference in a later word, both signs, bytes unsigned */
    }
    if (differ(30, 0xff, 0, 31) != 1 || differ(30, 0, 0, 31) != -1) {
        return 3; /* in the tail */
    }
    if (differ(30, 0xff, 0, 30) != 0) {
        return 4; /* past n */
    }
    if (differ(12, 0xff, 0, 16) != 1 || differ(15, 0, 0, 16) != -1) {
        return 5; /* the first and last byte of a word */
    }
    if (differ(14, 0xff, 1, 20) != 1 || differ(14, 0, 1, 20) != -1 || differ(14, 0, 1, 13) != 0) {
        return 6; /* unaligned: the byte loop */
    }
    if (differ(5, 0x80, 0, 3) != 0 || differ(1, 0x80, 0, 3) != 1) {
        return 7; /* under a word */
    }
    return 0;
}

int main(void)
{
    return checks();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
