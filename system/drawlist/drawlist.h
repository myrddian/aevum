/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef DRAWLIST_H
#define DRAWLIST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* The drawlist: drawing as a list of commands, recorded by LIBKIT and run by a desktop. A list is
 * little-endian 32-bit words. Each command starts with a header word, op | words << 16, where words
 * counts the whole command. Every operand is one int32 word, in target pixels. All names start dl_ or
 * Dl, so nothing clashes with LIBDRAW's draw_*.
 *
 *   DL_CLIP   x y w h          the clip, until the next CLIP, intersected with the target
 *   DL_FILL   x y w h index    a rectangle of one colour
 *   DL_STYLE  k fg bg          style k (0..15), used by TEXT; bit 8 of k (DL_STYLE_SMOOTH) selects the
 *                              smooth font for that style
 *   DL_TEXT   x y count bytes  count (char, style) byte pairs, packed little-endian, 8 x 16 glyphs
 *   DL_COPY   sx sy w h dx dy  a rectangle of the target moved within it
 *   DL_PIXELS x y w h          the same rectangle of the client's page
 *   DL_KEYED  x y w h key      as PIXELS, except where the page byte equals key
 *   DL_LINE     x0 y0 x1 y1 index          a line one pixel wide, both ends drawn
 *   DL_FRAME    x y w h index              the one pixel outline of a rectangle
 *   DL_ELLIPSE  x y w h index              the outline of the ellipse that fills a rectangle
 *   DL_DISC     x y w h index              that ellipse, filled
 *   DL_TRIANGLE x0 y0 x1 y1 x2 y2 index    a filled triangle, its edges drawn as LINEs
 *   DL_SURFACE  id sx sy w h dx dy key     a rectangle of surface id, except where its byte equals key,
 *                                          or all of it when key is DL_OPAQUE
 *
 * The points of LINE and TRIANGLE and the corners of the other shapes are within 16 bits, signed, and
 * a shape is at most DL_SHAPE_MAX wide and high. A surface is an image the desktop holds, named by the
 * handle it gave (gui.v1 types 22 to 24): what lies outside it is not drawn, and one that is not the
 * client's to use draws nothing. */
enum {
    DL_CLIP = 1,
    DL_FILL = 2,
    DL_STYLE = 3,
    DL_TEXT = 4,
    DL_COPY = 5,
    DL_PIXELS = 6,
    DL_KEYED = 7,
    DL_LINE = 8,
    DL_FRAME = 9,
    DL_ELLIPSE = 10,
    DL_DISC = 11,
    DL_TRIANGLE = 12,
    DL_SURFACE = 13
};

#define DL_STYLES 16
/* In STYLE's k word: text in this style is drawn from the smooth 8 x 16 font. */
#define DL_STYLE_SMOOTH 0x100u
#define DL_SHAPE_MAX 2047
#define DL_OPAQUE 0xffffffffu
#define DL_GLYPH_W 8
#define DL_GLYPH_H 16
/* The same value as KERR_INVALID in kernel/include/kernel.h. */
#define DL_INVALID (-4)

typedef struct DlList {
    uint32_t *words;
    int32_t capacity, count;
} DlList;

/* Each returns false, writing nothing, when the command would not fit. */
bool dl_clip(DlList *l, int32_t x, int32_t y, int32_t w, int32_t h);
bool dl_fill(DlList *l, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t index);
bool dl_style(DlList *l, int32_t k, uint8_t fg, uint8_t bg);
/* dl_style, with the smooth font when smooth is set. */
bool dl_style_font(DlList *l, int32_t k, uint8_t fg, uint8_t bg, bool smooth);
bool dl_text(DlList *l, int32_t x, int32_t y, const uint8_t *chars, const uint8_t *styles, int32_t count);
bool dl_copy(DlList *l, int32_t sx, int32_t sy, int32_t w, int32_t h, int32_t dx, int32_t dy);
/* PIXELS when key < 0, KEYED otherwise. */
bool dl_pixels(DlList *l, int32_t x, int32_t y, int32_t w, int32_t h, int32_t key);
bool dl_line(DlList *l, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t index);
/* op is DL_FRAME, DL_ELLIPSE or DL_DISC. */
bool dl_shape(DlList *l, uint32_t op, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t index);
bool dl_triangle(DlList *l, const int32_t points[6], uint8_t index);
/* source is x, y, w, h in the surface. Opaque when key < 0. */
bool dl_surface(DlList *l, int32_t id, const int32_t source[4], int32_t x, int32_t y, int32_t key);

/* An image SURFACE can draw from: height rows of stride bytes, of which width are its pixels. owner is
 * the client whose it is, or 0 for every client. An entry whose id is 0 is free. */
typedef struct {
    int32_t id, owner;
    const uint8_t *pixels;
    int32_t width, height, stride;
} DlSurface;

/* pixels and page must each be valid for stride * height bytes. A list in memory its client can still
 * write should be copied first: dl_run validates, then draws, and reads the list twice. */
/* The target image is stride x height bytes. page is the client's writable image, the same size.
 * font is 256 glyphs of 16 bytes, one byte per row, bit 7 the leftmost pixel. smooth is 16384 bytes, or
 * null: glyph c row r is the 4 bytes at c * 64 + r * 4, byte i holding pixel 2i in its low nibble and
 * pixel 2i + 1 in its high nibble, each a coverage 0..15. A smooth style draws fg where coverage is 8
 * or more and bg elsewhere; with no table it draws the classic glyph. */
typedef struct {
    uint8_t *pixels;
    int32_t stride, height;
    const uint8_t *page;
    const volatile uint8_t *font;
    const volatile uint8_t *smooth;
    const DlSurface *surfaces; /* surface_count of them, which SURFACE looks its id up in for owner */
    int32_t surface_count;
    int32_t owner;
} DlTarget;

/* Returns 0, or DL_INVALID for a malformed list, which is validated whole before anything is drawn.
 * bounds is {x, y, w, h}: the union of every rectangle drawn, or all zero when none was. */
int32_t dl_run(const DlTarget *t, const uint32_t *words, int32_t count, int32_t bounds[4]);

/* dl_run's validation alone, for a desktop that runs a list some other way: 0, or DL_INVALID. Only the
 * target's stride and height are read, and whether it has a page: PIXELS and KEYED need one. */
int32_t dl_check(const DlTarget *t, const uint32_t *words, int32_t count);

/* The drawing pass alone, without the validation, for a list that may change under it. It reads each
 * word once and never reads or writes outside the target, the page, the font or the list; a command
 * that is not well formed as read is skipped. dl_run calls it after validating. */
void dl_draw(const DlTarget *t, const uint32_t *words, int32_t count, int32_t bounds[4]);

/* For a desktop that runs a list some other way. A LINE, FRAME, ELLIPSE, DISC or TRIANGLE that dl_check
 * accepted is a set of rectangles that do not overlap: dl_shape_begin starts on the command c within
 * clip, x0, y0, x1, y1, and each dl_shape_next gives one as x, y, w, h until it returns false. */
typedef struct {
    uint32_t op;
    int32_t at[6];   /* the command's operands but its colour */
    int32_t clip[4];
    int32_t y, end, rows, span;
    int32_t left[2], right[2], next_left[2], next_right[2];
} DlShape;

void dl_shape_begin(DlShape *s, const uint32_t *c, const int32_t clip[4]);
bool dl_shape_next(DlShape *s, int32_t rect[4]);

/* The surface that id names for owner, or null. */
const DlSurface *dl_surface_find(const DlSurface *table, int32_t count, int32_t owner, int32_t id);
/* Where the SURFACE command c puts the pixels that from has, as x0, y0, x1, y1 in the target, before
 * any clip. False when it has none of them. */
bool dl_surface_part(const DlSurface *from, const uint32_t *c, int32_t part[4]);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
