/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "drawlist.h"

/* The shapes: LINE, FRAME, ELLIPSE, DISC and TRIANGLE, each as rectangles of one colour. Every row of
 * a shape is one or two spans, and rows that repeat the spans above them join into one rectangle, so
 * a FRAME is four and a DISC about one for each row. A desktop draws the same rectangles as the
 * software executor, so both draw the same pixels. */

typedef struct {
    int32_t left[2], right[2]; /* right is past the end; a span with right <= left is empty */
} Row;

static int32_t least(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static int32_t most(int32_t a, int32_t b)
{
    return a > b ? a : b;
}

/* A line takes max(dx, dy) steps along its longer axis, and by step i its other axis has advanced
 * (i * distance + bias) / major, as the graphics device's lines do (spec/abi/libdraw-v1.md). This is
 * the first step whose advance is k. Coordinates of 16 bits keep every product within 32. */
static uint32_t first_step(uint32_t k, uint32_t distance, uint32_t major, uint32_t bias)
{
    return k == 0 ? 0 : k > distance ? major + 1 : 1u + (k * major - bias - 1u) / distance;
}

/* The span of the line p[0], p[1] to p[2], p[3] on row y, false when it has none there. */
static bool line_row(const int32_t *p, int32_t y, int32_t *left, int32_t *right)
{
    uint32_t dx = (uint32_t)(p[2] > p[0] ? p[2] - p[0] : p[0] - p[2]);
    uint32_t dy = (uint32_t)(p[3] > p[1] ? p[3] - p[1] : p[1] - p[3]);
    int32_t way = p[2] < p[0] ? -1 : 1;
    if (y < least(p[1], p[3]) || y > most(p[1], p[3])) {
        return false;
    }
    uint32_t k = (uint32_t)(y > p[1] ? y - p[1] : p[1] - y);
    uint32_t first = 0, last = dx;
    if (dy > dx) {
        first = (k * dx + (dy - (way < 0 ? 1u : 0u)) / 2) / dy;
        last = first;
    } else if (dy > 0) {
        uint32_t bias = (dx - (p[3] < p[1] ? 1u : 0u)) / 2;
        first = first_step(k, dy, dx, bias);
        last = first_step(k + 1, dy, dx, bias) - 1;
    }
    int32_t a = p[0] + way * (int32_t)first, b = p[0] + way * (int32_t)last;
    *left = least(a, b);
    *right = most(a, b) + 1;
    return true;
}

static uint32_t root(uint32_t n)
{
    uint32_t r = 0;
    for (uint32_t bit = 1u << 15; bit; bit >>= 1) {
        uint32_t next = r | bit;
        r = next * next <= n ? next : r;
    }
    return r;
}

/* The first column of row r of an ellipse that fills w x h: a pixel belongs to it when its centre
 * does. Sizes of DL_SHAPE_MAX keep the square, scaled by 1024, within 32 bits. Every row has at least
 * its middle, and the middle rows are as wide as the box. r is in the upper half. */
static int32_t ellipse_left(int32_t w, int32_t h, int32_t r)
{
    if (r >= (h - 1) / 2) {
        return 0;
    }
    int32_t v = 2 * r + 1 - h;
    int32_t chord = w * (int32_t)root((uint32_t)(h * h - v * v) << 10) / (h * 32);
    return least((most(w - 1 - chord, 0) + 1) / 2, (w - 1) / 2);
}

/* An outline's row: from its edge to where the row further out begins, so that the outline has no
 * gap. */
static void ellipse_row(const DlShape *s, int32_t r, Row *out)
{
    int32_t x = s->at[0], w = s->at[2], h = s->at[3];
    int32_t near = least(r, h - 1 - r);
    int32_t left = ellipse_left(w, h, near);
    int32_t end = near > 0 && s->op == DL_ELLIPSE ? most(ellipse_left(w, h, near - 1), left + 1) : w;

    out->left[0] = x + left;
    out->right[0] = x + w - left;
    if (end < w - end) {
        out->right[0] = x + end;
        out->left[1] = x + w - end;
        out->right[1] = x + w - left;
    }
}

static void frame_row(const DlShape *s, int32_t r, Row *out)
{
    int32_t x = s->at[0], w = s->at[2];

    out->left[0] = x;
    out->right[0] = x + w;
    if (r > 0 && r < s->at[3] - 1 && w > 2) {
        out->right[0] = x + 1;
        out->left[1] = x + w - 1;
        out->right[1] = x + w;
    }
}

/* From the leftmost to the rightmost of the three edges, whose lines are part of the triangle. */
static void triangle_row(const DlShape *s, int32_t y, Row *out)
{
    const int32_t edges[8] = {s->at[0], s->at[1], s->at[2], s->at[3], s->at[4], s->at[5], s->at[0], s->at[1]};
    bool any = false;

    for (int32_t i = 0; i < 3; i++) {
        int32_t left, right;
        if (line_row(edges + 2 * i, y, &left, &right)) {
            out->left[0] = any ? least(out->left[0], left) : left;
            out->right[0] = any ? most(out->right[0], right) : right;
            any = true;
        }
    }
}

/* Row y of the shape, inside the clip's columns. */
static void row_of(const DlShape *s, int32_t y, int32_t left[2], int32_t right[2])
{
    Row row = {{0, 0}, {0, 0}};

    if (s->op == DL_LINE) {
        line_row(s->at, y, &row.left[0], &row.right[0]);
    } else if (s->op == DL_TRIANGLE) {
        triangle_row(s, y, &row);
    } else if (s->op == DL_FRAME) {
        frame_row(s, y - s->at[1], &row);
    } else {
        ellipse_row(s, y - s->at[1], &row);
    }
    for (int32_t i = 0; i < 2; i++) {
        left[i] = most(row.left[i], s->clip[0]);
        right[i] = most(least(row.right[i], s->clip[2]), left[i]);
    }
}

void dl_shape_begin(DlShape *s, const uint32_t *c, const int32_t clip[4])
{
    int32_t top, bottom;

    s->op = c[0] & 0xffffu;
    for (int32_t i = 0; i < 6; i++) {
        s->at[i] = i + 2 < (int32_t)(c[0] >> 16) ? (int32_t)c[i + 1] : 0;
    }
    memcpy(s->clip, clip, sizeof s->clip);
    if (s->op == DL_LINE || s->op == DL_TRIANGLE) {
        top = least(s->at[1], s->at[3]);
        bottom = most(s->at[1], s->at[3]) + 1;
        if (s->op == DL_TRIANGLE) {
            top = least(top, s->at[5]);
            bottom = most(bottom, s->at[5] + 1);
        }
    } else {
        top = s->at[1];
        bottom = s->at[2] > 0 ? top + s->at[3] : top;
    }
    s->y = most(top, clip[1]);
    s->end = least(bottom, clip[3]);
    s->rows = 0;
    s->span = 0;
    if (s->y < s->end) {
        row_of(s, s->y, s->left, s->right);
    }
}

/* s->left and s->right are row y's spans, and rows how many rows from it have the same, 0 until they
 * are counted; next_left and next_right are then those of the row after them. */
bool dl_shape_next(DlShape *s, int32_t rect[4])
{
    while (s->y < s->end) {
        if (s->rows == 0) {
            for (s->rows = 1; s->y + s->rows < s->end; s->rows++) {
                row_of(s, s->y + s->rows, s->next_left, s->next_right);
                if (memcmp(s->next_left, s->left, sizeof s->left) != 0 ||
                    memcmp(s->next_right, s->right, sizeof s->right) != 0) {
                    break;
                }
            }
        }
        while (s->span < 2) {
            int32_t i = s->span++;
            if (s->right[i] > s->left[i]) {
                rect[0] = s->left[i];
                rect[1] = s->y;
                rect[2] = s->right[i] - s->left[i];
                rect[3] = s->rows;
                return true;
            }
        }
        s->y += s->rows;
        s->rows = 0;
        s->span = 0;
        memcpy(s->left, s->next_left, sizeof s->left);
        memcpy(s->right, s->next_right, sizeof s->right);
    }
    return false;
}

const DlSurface *dl_surface_find(const DlSurface *table, int32_t count, int32_t owner, int32_t id)
{
    for (int32_t i = 0; i < count; i++) {
        if (table[i].id == id && id > 0 && (table[i].owner == owner || table[i].owner == 0)) {
            return &table[i];
        }
    }
    return NULL;
}

bool dl_surface_part(const DlSurface *from, const uint32_t *c, int32_t part[4])
{
    int32_t sx = (int32_t)c[2], sy = (int32_t)c[3];
    int32_t x = (int32_t)c[6] - sx, y = (int32_t)c[7] - sy; /* where the surface's corner would be */

    part[0] = x + most(sx, 0);
    part[1] = y + most(sy, 0);
    part[2] = x + least(sx + (int32_t)c[4], from->width);
    part[3] = y + least(sy + (int32_t)c[5], from->height);
    return part[2] > part[0] && part[3] > part[1];
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
