/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The V1 raster and glyph plane. Fill the draw page immediately, then
// submit the border and icon queue at vertical blank before flipping.
static Bool look_open;
static U32 icon_handles[ICON_BITMAPS];

static U0 ScreenCells(I32 x, I32 y, U32 *words, I32 count)
{
    glyph_activity = glyph_activity || y != GUI_WHO_ROW;
    gfx_glyph_cells(x, y, words, count);
}

static U0 ScreenRows(I32 x, I32 y, U32 *words, I32 stride, I32 w, I32 h)
{
    glyph_activity = true;
    gfx_glyph_rows(x, y, words, stride, w, h);
}

#define ScreenMove gfx_glyph_move
#define ScreenFill gfx_fill
#define ScreenFont gfx_glyph_load

static U0 ScreenClose()
{
    gfx_close();
}

static I32 DisplayOpen(Bool boot)
{
    memset(icon_handles, 0, sizeof(icon_handles));
    look_open = false;
    return gfx_open(CONS32_GFX_BUFFERED_1024, 0);
}

static I32 ScreenPlane()
{
    Cons32GfxGlyphs glyphs = {1, CONS32_GFX_GLYPH_8X16, 0, 0, 0};
    return gfx_glyphs(&glyphs);
}

static U0 ScreenPalette(class Theme *t)
{
    for (I32 i = 0; i < THEME_COLOURS; i++) {
        gfx_palette_set(i, t->palette[i]);
    }
}

static U0 ScreenWait()
{
    gfx_wait_frame(NULL);
}

static U0 ScreenFinish(class GuiState *g)
{
    if (g->presented) {
        gfx_present(NULL);
    }
}

static Bool ScreenCopy(class Pane *p, I32 x, I32 y, I32 w, I32 h, I32 *now)
{
    return gfx_raster_copy(p->x + x, p->y + GUI_CELL_H + y, p->surface + y * p->surface_w + x,
                           p->surface_w, w, h) == CONS32_DEVICE_OK;
}

// Adds an entry to this draw's queue, beginning the queue with the first.
static U0 LookAdd(Cons32GfxBlit *blit, U32 op)
{
    I32 status;

    if (!look_open) {
        status = gfx_queue_begin();
        if (status != CONS32_DEVICE_OK) {
            LookError("queue", status);
            return;
        }
        look_open = true;
    }
    status = gfx_queue_add(blit, op);
    if (status != CONS32_DEVICE_OK) {
        LookError("queue", status);
    }
}

// Starts this draw's queue at the next vertical blank. Returns whether one was begun.
static Bool LookSubmit()
{
    I32 status;

    if (!look_open) {
        return false;
    }
    look_open = false;
    status = gfx_queue_submit(CONS32_GFX_AT_VBLANK);
    if (status != CONS32_DEVICE_OK) {
        LookError("queue", status);
    }
    return true;
}

static U0 BorderFill(I32 x, I32 y, I32 w, I32 h, U32 colour)
{
    Cons32GfxBlit blit;

    memset(&blit, 0, sizeof(blit));
    blit.destination = CONS32_GFX_RASTER;
    blit.destination_x = x;
    blit.destination_y = y;
    blit.width = w;
    blit.height = h;
    blit.key = colour;
    LookAdd(&blit, CONS32_GFX_QUEUE_FILL);
}

// A line from (x0, y0) to (x1, y1), both included.
static U0 BorderLine(I32 x0, I32 y0, I32 x1, I32 y1, U32 colour)
{
    Cons32GfxBlit blit;

    memset(&blit, 0, sizeof(blit));
    blit.destination = CONS32_GFX_RASTER;
    blit.destination_x = x0;
    blit.destination_y = y0;
    blit.source_x = x1;
    blit.source_y = y1;
    blit.key = colour;
    LookAdd(&blit, CONS32_GFX_QUEUE_LINE);
}

static I32 ScreenIcon(I32 i, U8 *bits)
{
    I32 status;
    if (icon_handles[i] == 0) {
        status = gfx_bitmap_alloc(2, ICON_SIZE, &icon_handles[i]);
        if (status != CONS32_DEVICE_OK) {
            icon_handles[i] = 0;
            return status;
        }
    }
    return gfx_bitmap_upload(icon_handles[i], bits, ICON_SIZE * ICON_STRIDE, ICON_STRIDE);
}

static U0 ScreenExpand(I32 i, I32 x, I32 y, U32 fg, U32 bg)
{
    Cons32GfxBlit blit;
    memset(&blit, 0, sizeof(blit));
    blit.source = icon_handles[i];
    blit.destination = CONS32_GFX_RASTER;
    blit.destination_x = x;
    blit.destination_y = y;
    blit.width = ICON_SIZE;
    blit.height = ICON_SIZE;
    blit.key = fg | bg << 8;
    LookAdd(&blit, CONS32_GFX_QUEUE_EXPAND);
}

// The display Copper list of the frame bar's band.
static I32 LookBand()
{
    I32 status = gfx_copper_begin(CONS32_GFX_COPPER_DISPLAY);

    if (status == CONS32_DEVICE_OK) {
        status = gfx_copper_move(0, CONS32_COPPER_GLYPH_CONTROL, 1 | CONS32_GFX_GLYPH_16X16 << 1);
    }
    if (status == CONS32_DEVICE_OK) {
        status = gfx_copper_move(0, CONS32_COPPER_GLYPH_FONT, LOOK_LARGE_FONT);
    }
    if (status == CONS32_DEVICE_OK) {
        status = gfx_copper_move(GUI_CELL_H, CONS32_COPPER_GLYPH_CONTROL, 1);
    }
    if (status == CONS32_DEVICE_OK) {
        status = gfx_copper_move(GUI_CELL_H, CONS32_COPPER_GLYPH_FONT, 0);
    }
    if (status == CONS32_DEVICE_OK) {
        status = gfx_copper_commit(NULL);
    }
    return status;
}

static I32 ScreenDisable()
{
    return gfx_copper_disable(CONS32_GFX_COPPER_DISPLAY, NULL);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
