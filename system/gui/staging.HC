/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Tiled bodies never overlap. Their visible images therefore fit into
// one screen-sized VRAM allocation, even if their full surfaces do not.
// Pack in pane order. Retire all old views on a layout change, including
// views of closed panes whose Pane records have already been recycled.
class PaneCopy {
    CoreView image;
    CoreRect rect;
    I32 x, y;
    U32 edges;
};

static CoreView images[GUI_PANES_MAX];
static class PaneCopy copies[GUI_PANES_MAX];
static I32 image_count, copy_count;
static U32 image_bytes;
static Bool ScreenDraft();
static U0 BenchPixels(U32 edges, U32 bytes);

static U0 ScreenLayout()
{
    while (image_count && !failure) {
        failure = core_drop_view(display, images[image_count - 1]);
        if (!failure) {
            image_count--;
        }
    }
    image_bytes = 0;
}

// A forced redraw reaches this function first with the entire visible
// rectangle, after PixelPaneDraw decrements the number of pages left.
static U0 ScreenImage(class Pane *p, I32 w, I32 h)
{
    CoreSurface s = {image_bytes, w, h, w, 8, CORE_VRAM, 0, 0};
    failure = core_view(display, pixels, &s, &p->image);
    if (!failure) {
        images[image_count++] = p->image;
        p->image_offset = image_bytes;
        image_bytes += w * h;
    }
}

// Only new damage crosses the upload port. Expand to enclosing words in
// the same row. Packed rows use one upload for the entire vertical span.
static U0 ScreenUpload(class Pane *p, I32 x, I32 y, I32 w, I32 h)
{
    I32 stride = p->surface_w < p->w ? p->surface_w : p->w;
    I32 height = p->surface_h < p->h - GUI_CELL_H ? p->surface_h : p->h - GUI_CELL_H;
    CoreResource target = pixels;
    if (p->texture) {
        // Floating windows retain even the portion outside the viewport.
        target = p->texture;
        stride = p->surface_w;
        height = p->surface_h;
    }
    I32 right = (x + w + 3) & ~3;
    I32 end = y + h;
    x &= ~3;
    w = (right < stride ? right : stride) - x;
    h = (end < height ? end : height) - y;
    if (w <= 0 || h <= 0 || failure) {
        return;
    }
    U8 *src = p->surface + y * p->surface_w + x;
    U32 offset = p->image_offset + y * stride + x;
    if (w == p->surface_w) {
        failure = core_upload(display, target, offset, src, w * h, NULL);
        return;
    }
    for (I32 row = 0; row < h && !failure; row++) {
        failure = core_upload(display, target, offset, src + row * p->surface_w, w, NULL);
        offset += stride;
    }
}

static Bool ScreenCopy(class Pane *p, I32 x, I32 y, I32 w, I32 h, I32 *now)
{
    if (failure) {
        return false;
    }
    if (p->pages == GUI_RASTER_PAGES - 1) {
        ScreenImage(p, w, h);
        ScreenUpload(p, x, y, w, h);
    } else if (now[2] && now[3]) {
        ScreenUpload(p, now[0], now[1], now[2], now[3]);
    }
    if (failure) {
        return false;
    }
    class PaneCopy *copy = &copies[copy_count++];
    copy->image = p->image;
    copy->x = p->x + x;
    copy->y = p->y + GUI_CELL_H + y;
    copy->rect.x = x;
    copy->rect.y = y;
    copy->rect.w = w;
    copy->rect.h = h;
    return true;
}

// Add the time to record each deferred copy to its own pane's upload time.
static U0 ScreenCopyTiming(U32 edges)
{
    if (!failure && copy_count) {
        copies[copy_count - 1].edges = edges;
    }
}

// Recording the first COPY pins the shared allocation. Finish every
// pane upload before referring to any of its views in the draft.
static U0 ScreenCopies()
{
    for (I32 i = 0; i < copy_count && !failure; i++) {
        class PaneCopy *copy = &copies[i];
        U32 start = TimeEdges();
        if (ScreenDraft()) {
            failure = draw_copy(&draft, back, copy->x, copy->y, copy->image, copy->rect, 0);
        }
        if (!failure) {
            BenchPixels(copy->edges + (TimeEdges() - start), copy->rect.w * copy->rect.h);
        }
    }
    copy_count = 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
