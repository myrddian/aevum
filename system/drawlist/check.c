/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "drawlist_internal.h"

/* Whether a list is well formed. */

#define DL_LIMIT (1 << 24)
#define DL_POINT 32768

static bool sane(int32_t v)
{
    return v > -DL_LIMIT && v < DL_LIMIT;
}

static bool rect_ok(const uint32_t *c)
{
    return sane((int32_t)c[1]) && sane((int32_t)c[2]) && (int32_t)c[3] >= 0 && (int32_t)c[3] < DL_LIMIT &&
           (int32_t)c[4] >= 0 && (int32_t)c[4] < DL_LIMIT;
}

static bool copy_ok(const DlTarget *t, const uint32_t *c)
{
    int32_t sx = (int32_t)c[1], sy = (int32_t)c[2], w = (int32_t)c[3], h = (int32_t)c[4];
    return rect_ok(c) && sane((int32_t)c[5]) && sane((int32_t)c[6]) && sx >= 0 && sy >= 0 &&
           sx + w <= t->stride && sy + h <= t->height;
}

/* The operands only: the style bytes after them are read, and masked, when the glyphs are drawn. */
static bool text_ok(const uint32_t *c, uint32_t words)
{
    int32_t count = (int32_t)c[3];
    return sane((int32_t)c[1]) && sane((int32_t)c[2]) && count >= 0 && count <= 0xffff &&
           words == 4u + (uint32_t)((2 * count + 3) / 4);
}

static bool styles_ok(const uint32_t *c)
{
    int32_t count = (int32_t)c[3];
    for (int32_t i = 0; i < count; i++) {
        if (((c[4 + i / 2] >> (16 * (i & 1) + 8)) & 0xffu) >= DL_STYLES) {
            return false;
        }
    }
    return true;
}

/* A point the graphics device can draw a line to. */
static bool point_ok(const uint32_t *c)
{
    return (int32_t)c[0] >= -DL_POINT && (int32_t)c[0] < DL_POINT && (int32_t)c[1] >= -DL_POINT &&
           (int32_t)c[1] < DL_POINT;
}

static bool box_ok(const uint32_t *c)
{
    return point_ok(c + 1) && c[3] <= DL_SHAPE_MAX && c[4] <= DL_SHAPE_MAX;
}

/* The part of a surface may lie outside it, and the surface need not be live: only what both have is
 * drawn. */
static bool surface_ok(const uint32_t *c)
{
    return (int32_t)c[1] > 0 && rect_ok(c + 1) && sane((int32_t)c[6]) && sane((int32_t)c[7]) &&
           (c[8] < 256 || c[8] == DL_OPAQUE);
}

/* TEXT's style bytes, which its words after the operands hold, are checked by styles_ok. */
bool dl_command_ok(const DlTarget *t, const uint32_t *c)
{
    uint32_t words = c[0] >> 16;
    switch (c[0] & 0xffffu) {
    case DL_CLIP:
        return words == 5 && rect_ok(c);
    case DL_FILL:
        return words == 6 && rect_ok(c) && c[5] < 256;
    case DL_STYLE:
        return words == 4 && (c[1] & ~(DL_STYLES - 1u | DL_STYLE_SMOOTH)) == 0 && c[2] < 256 &&
               c[3] < 256;
    case DL_TEXT:
        return words >= 4 && text_ok(c, words);
    case DL_COPY:
        return words == 7 && copy_ok(t, c);
    case DL_PIXELS:
        return t->page && words == 5 && rect_ok(c);
    case DL_KEYED:
        return t->page && words == 6 && rect_ok(c) && c[5] < 256;
    case DL_LINE:
        return words == 6 && point_ok(c + 1) && point_ok(c + 3) && c[5] < 256;
    case DL_FRAME:
    case DL_ELLIPSE:
    case DL_DISC:
        return words == 6 && box_ok(c) && c[5] < 256;
    case DL_TRIANGLE:
        return words == 8 && point_ok(c + 1) && point_ok(c + 3) && point_ok(c + 5) && c[7] < 256;
    case DL_SURFACE:
        return words == DL_WORDS_MAX && surface_ok(c);
    default:
        return false;
    }
}

static bool command_ok(const DlTarget *t, const uint32_t *c)
{
    return dl_command_ok(t, c) && ((c[0] & 0xffffu) != DL_TEXT || styles_ok(c));
}

static bool list_ok(const DlTarget *t, const uint32_t *words, int32_t count)
{
    if (count < 0 || t->stride < 0 || t->height < 0) {
        return false;
    }
    for (int32_t at = 0; at < count;) {
        uint32_t n = words[at] >> 16;
        if (n == 0 || n > (uint32_t)(count - at) || !command_ok(t, words + at)) {
            return false;
        }
        at += (int32_t)n;
    }
    return true;
}

int32_t dl_check(const DlTarget *t, const uint32_t *words, int32_t count)
{
    return list_ok(t, words, count) ? 0 : DL_INVALID;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
