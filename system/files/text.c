/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

void text_add(char *out, size_t max, const char *text)
{
    size_t length = strlen(out);

    while (*text && length + 1 < max) {
        out[length++] = *text++;
    }
    out[length] = '\0';
}

void text_number(char *out, size_t max, uint32_t number)
{
    char digits[16];
    int32_t at = sizeof(digits) - 1;
    int32_t n = 0;

    digits[at] = '\0';
    do {
        if (n && n % 3 == 0) {
            digits[--at] = ',';
        }
        digits[--at] = (char)('0' + number % 10);
        number /= 10;
        n++;
    } while (number);
    text_add(out, max, digits + at);
}

void text_size(char *out, size_t max, const Entry *e)
{
    out[0] = '\0';
    if (e->size < 0) {
        return;
    }
    text_number(out, max, (uint32_t)e->size);
    if (e->kind == KIND_FOLDER) {
        text_add(out, max, e->size == 1 ? " item" : " items");
    }
}

/* clusters of 512 bytes, as megabytes with one decimal, or as kilobytes when there is less than one. */
void text_free(char *out, size_t max, uint32_t clusters)
{
    uint32_t kilobytes = clusters / 2;

    if (kilobytes < 1024) {
        text_number(out, max, kilobytes);
        text_add(out, max, " KB free");
        return;
    }
    text_number(out, max, kilobytes / 1024);
    text_add(out, max, ".");
    text_number(out, max, kilobytes % 1024 * 10 / 1024);
    text_add(out, max, " MB free");
}

const char *text_error(int32_t status)
{
    switch (status) {
    case KERR_NOT_FOUND:
        return "It is no longer there.";
    case KERR_EXISTS:
        return "That name is taken.";
    case KERR_NO_SPACE:
        return "The disk is full.";
    case KERR_INVALID:
        return "The path would be too long or too deep.";
    case KERR_BUSY:
        return "Another program is using it.";
    case KERR_CORRUPT:
        return "It holds a damaged name. Run fsck.";
    default:
        return "The disk reports an error.";
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
