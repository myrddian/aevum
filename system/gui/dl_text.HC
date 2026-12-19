/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// TEXT on the GPU path for draw lists (draw_gpu.HC), on V2: the tile program (tile_text.HC) draws a
// list's runs into the window's texture, in batches. A run waits in the batch, in a group with the
// runs that share its place on the 8-pixel tile grid and, if its glyphs are clipped, its clip. A
// flush lays each group out in rows of its own in the staging map, two entries a glyph as TileUpdate
// writes them, and queues the batch in the ring (draw_ring.HC) as one band: the texture's pixels as
// its backdrop, then a tile draw for each group (dl_text_band.HC). Style slot k is palette bank k.
// A smooth style's runs are drawn from the smooth atlas (smooth_text.HC) in groups of their own.
// The batch is flushed before a command that touches one of its runs, before a STYLE that changes a
// slot one of its runs uses, and when it is full, so every command still lands in list order.

#define TEXT_RUNS 256
#define TEXT_GROUPS 6
#define TEXT_MAP_W 128
#define TEXT_MAP_ROWS 96
#define TEXT_BANDS 16
#define TEXT_DRAWS 48
#define TEXT_LINES 96
#define TEXT_BLANK (TILE_HALF + 2 * ' ')

class TextRun {
    U32 *c;        // the TEXT command, in the GUI's copy of the list
    I32 group;
    I32 v[4];      // its part inside the clip, x0, y0, x1, y1
};

class TextGroup {
    I32 key;       // the grid, x & 7 | (y & 7) << 3, 64 when its glyphs are clipped, 128 when smooth
    I32 clip[4];   // a clipped group's clip
    I32 box[4];    // the union of its runs' parts
    I32 x, y;      // the image point of its first map entry
    I32 w, h;      // its size in map entries
};

// The batch's runs of one height on one row: at most a glyph tall, kept in order of y0.
class TextLine {
    I32 y0, y1, x0, x1;
};

class TextDraw {
    CoreRect area; // within the image
    I32 x, y;      // the image point that map row 0, column 0 would be at
    Bool smooth;   // drawn from the smooth atlas
};

class TextBand {
    CoreRect area; // the union of its draws
    I32 first, count;
};

static class TextRun text_runs[TEXT_RUNS];
static class TextGroup text_groups[TEXT_GROUPS];
static I32 text_run_count, text_group_count;
static class TextLine text_lines[TEXT_LINES]; // where the batch's runs are
static I32 text_line_count;
static I32 text_box[4]; // and their union
static U32 text_used;   // the style slots they use
static U8 text_fg[DL_STYLES], text_bg[DL_STYLES];
static U32 text_smooth;                  // the style slots in the smooth font
static U8 text_ramp[DL_STYLES][16];      // and their shades' palette entries
static class Pane *text_pane;

// What the flushes left for the ring's next drain.
static U16 text_map[TEXT_MAP_ROWS * TEXT_MAP_W];
static U16 text_spare[2 * TEXT_MAP_W]; // where a glyph half outside its group's rows is written
static I32 text_rows;
static class TextBand text_bands[TEXT_BANDS];
static class TextDraw text_draws[TEXT_DRAWS];
static U8 text_remaps[TEXT_BANDS][256];
static I32 text_band_count, text_draw_count;

static U0 TextFlush();
static U0 TextClear();

// A list starts with an empty batch and no styles set.
static U0 TextBegin(class Pane *p)
{
    TextClear();
    text_pane = p;
    memset(text_fg, 0, sizeof(text_fg));
    memset(text_bg, 0, sizeof(text_bg));
    text_smooth = 0;
}

static Bool BoxesMeet(I32 *a, I32 *b)
{
    return a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3];
}

static U0 BoxJoin(I32 *box, I32 *v)
{
    if (box[2] <= box[0]) {
        memcpy(box, v, 4 * sizeof(I32));
        return;
    }
    box[0] = v[0] < box[0] ? v[0] : box[0];
    box[1] = v[1] < box[1] ? v[1] : box[1];
    box[2] = v[2] > box[2] ? v[2] : box[2];
    box[3] = v[3] > box[3] ? v[3] : box[3];
}

// The style slots a run uses. A LIBKIT run has one, which the words show without a look at each glyph.
static U32 TextSlots(U32 *c)
{
    U32 *w = c + 4;
    I32 count = c[3];
    I32 words = count >> 1;
    U32 any = 0;
    U32 all = 0xFFFFFFFFu;
    for (I32 i = 0; i < words; i++) {
        any |= w[i];
        all &= w[i];
    }
    if (count & 1) {
        U32 last = w[words] & 0xFFFF;
        any |= last | last << 16;
        all &= last | last << 16;
    }
    if (!count) {
        return 0;
    }
    if (!((any ^ all) & 0x0F000F00u) && ((all >> 8) & 15) == ((all >> 24) & 15)) {
        return 1u << ((all >> 8) & 15);
    }
    U32 mask = 0;
    for (I32 i = 0; i < count; i++) {
        mask |= 1u << ((w[i >> 1] >> (16 * (i & 1) + 8)) & 15);
    }
    return mask;
}

// The group's map entries cover its box, from the grid point at or before its top left.
static U0 TextGrid(class TextGroup *g)
{
    g->x = g->box[0] - ((g->box[0] - (g->key & 7)) & 7);
    g->y = g->box[1] - ((g->box[1] - ((g->key >> 3) & 7)) & 7);
    g->w = (g->box[2] - g->x + 7) >> 3;
    g->h = (g->box[3] - g->y + 7) >> 3;
}

static I32 TextRowsUsed()
{
    I32 rows = 0;
    for (I32 i = 0; i < text_group_count; i++) {
        rows += text_groups[i].h;
    }
    return rows;
}

// The group the run joins, its box grown by v, or -1 when the batch must be flushed first.
static I32 TextGroupFor(I32 key, I32 *clip, I32 *v)
{
    I32 found = -1;
    for (I32 i = 0; i < text_group_count; i++) {
        class TextGroup *g = &text_groups[i];
        if (g->key == key && (!(key & 64) || !memcmp(g->clip, clip, sizeof(g->clip)))) {
            found = i;
        }
    }
    if (found < 0 && text_group_count == TEXT_GROUPS) {
        return -1;
    }
    class TextGroup grown;
    if (found >= 0) {
        memcpy(&grown, &text_groups[found], sizeof(grown));
    } else {
        memset(&grown, 0, sizeof(grown));
        grown.key = key;
        memcpy(grown.clip, clip, sizeof(grown.clip));
    }
    I32 rows = TextRowsUsed() - grown.h;
    BoxJoin(grown.box, v);
    TextGrid(&grown);
    if (grown.w > TEXT_MAP_W || rows + grown.h > TEXT_MAP_ROWS) {
        return -1;
    }
    // Groups are drawn one after another, so a run must not meet another group's runs.
    for (I32 i = 0; i < text_group_count; i++) {
        if (i != found && BoxesMeet(text_groups[i].box, grown.box)) {
            return -1;
        }
    }
    if (found < 0) {
        found = text_group_count++;
    }
    memcpy(&text_groups[found], &grown, sizeof(grown));
    return found;
}

// Joins v to the line of its rows, which a list's runs mostly reach in order.
static U0 TextExtent(I32 *v)
{
    I32 at = text_line_count;
    while (at > 0 && text_lines[at - 1].y0 > v[1]) {
        at--;
    }
    for (I32 i = at - 1; i >= 0 && text_lines[i].y0 == v[1]; i--) {
        class TextLine *l = &text_lines[i];
        if (l->y1 == v[3]) {
            l->x0 = v[0] < l->x0 ? v[0] : l->x0;
            l->x1 = v[2] > l->x1 ? v[2] : l->x1;
            BoxJoin(text_box, v);
            return;
        }
    }
    memmove(&text_lines[at + 1], &text_lines[at], (text_line_count - at) * sizeof(class TextLine));
    text_lines[at].y0 = v[1];
    text_lines[at].y1 = v[3];
    text_lines[at].x0 = v[0];
    text_lines[at].x1 = v[2];
    text_line_count++;
    BoxJoin(text_box, v);
}

// Adds the TEXT command c, whose part inside clip is v, to the batch. False when the tile program
// cannot draw it, as for a run with styles in both fonts, which leaves it to the caller.
static Bool TextAdd(U32 *c, I32 *clip, I32 *v)
{
    I32 x = c[1];
    I32 y = c[2];
    U32 slots = TextSlots(c);
    U32 smooth = slots & text_smooth;
    if (smooth && smooth != slots) {
        return false;
    }
    Bool whole = v[0] == x && v[1] == y && v[2] == x + 8 * (I32)c[3] && v[3] == y + DL_GLYPH_H;
    I32 key = (x & 7) | (y & 7) << 3 | (whole ? 0 : 64) | (smooth ? 128 : 0);
    Bool room = text_run_count < TEXT_RUNS && text_line_count < TEXT_LINES;
    I32 g = room ? TextGroupFor(key, clip, v) : -1;
    if (g < 0) {
        TextFlush();
        g = TextGroupFor(key, clip, v);
        if (g < 0) {
            return false;
        }
    }
    class TextRun *r = &text_runs[text_run_count++];
    r->c = c;
    r->group = g;
    memcpy(r->v, v, sizeof(r->v));
    text_used |= slots;
    TextExtent(v);
    return true;
}

// Before a command that draws into, or copies from, the box v: the runs it meets are drawn first.
static U0 TextTouch(I32 *v)
{
    if (!text_run_count || !BoxesMeet(v, text_box)) {
        return;
    }
    // From the lowest line up, to the first that ends above v: every line before it does too.
    for (I32 i = text_line_count - 1; i >= 0 && text_lines[i].y0 + DL_GLYPH_H > v[1]; i--) {
        class TextLine *l = &text_lines[i];
        if (l->y0 < v[3] && l->y1 > v[1] && l->x0 < v[2] && l->x1 > v[0]) {
            TextFlush();
            return;
        }
    }
}

// STYLE k fg bg: a run in the batch keeps the colours and the font it was given.
static U0 TextStyle(I32 k, U8 fg, U8 bg, Bool smooth)
{
    U32 bit = 1u << k;
    if ((text_used & bit) && (text_fg[k] != fg || text_bg[k] != bg || ((text_smooth & bit) != 0) != smooth)) {
        TextFlush();
    }
    text_fg[k] = fg;
    text_bg[k] = bg;
    text_smooth = smooth ? text_smooth | bit : text_smooth & ~bit;
    if (smooth) {
        SmoothRamp(text_ramp[k], fg, bg, &text_pane->smooth_pairs);
    }
}

#include "dl_text_band.HC"

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
