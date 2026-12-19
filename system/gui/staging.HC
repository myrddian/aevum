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

// Pack one tall, narrow floating-window patch per frame. The single upload
// and VRAM copy replace one guarded port transaction per scanline. Other
// clients still have the row path while this view is pinned by the draft.
static U32 packed_patch[8192];
static CoreResource patch_buffer;
static CoreView patch_view;
static class Pane *packed_client;

static Bool PackPatch(class Pane *p, U8 *src, I32 x, I32 y, I32 w, I32 h)
{
    if (packed_client || h < 8 || w * h > sizeof(packed_patch)) {
        return false;
    }
    CoreSurface s = {0, w, h, w, 8, CORE_VRAM, 0, 0};
    CoreSurface old;
    if (!patch_buffer && core_alloc(display, CORE_VRAM, sizeof(packed_patch), 0, &patch_buffer)) {
        return false;
    }
    if (patch_view && !core_view_info(display, patch_view, &old) &&
        (old.width != w || old.height != h)) {
        failure = core_drop_view(display, patch_view);
        patch_view = 0;
    }
    if (!failure && (!patch_view || core_view_info(display, patch_view, &old))) {
        failure = core_view(display, patch_buffer, &s, &patch_view);
    }
    for (I32 row = 0; row < h; row++) {
        __builtin_movew(packed_patch + row * (w / 4), (U32 *)src, w / 4);
        src += p->surface_w;
    }
    if (!failure) {
        failure = core_upload(display, patch_buffer, 0, (U8 *)packed_patch, w * h, NULL);
    }
    if (ScreenDraft()) {
        CoreRect r = {0, 0, w, h};
        failure = draw_copy(&draft, p->image, x, y, patch_view, r, 0);
    }
    packed_client = p;
    return true;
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
    U32 offset = (p->texture ? 0 : p->image_offset) + y * stride + x;
    if (w == p->surface_w) {
        failure = core_upload(display, target, offset, src, w * h, NULL);
        return;
    }
    if (p->texture && CompactDisplay() && PackPatch(p, src, x, y, w, h)) {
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
    if (p->texture) {
        // A tiled pane with a texture (tile_gpu.HC) holds its whole surface there already. On the GPU
        // path the texture is current and the GUI's copy stale, so nothing is uploaded.
        if (!p->draw_gpu && now[2] && now[3]) {
            ScreenUpload(p, now[0], now[1], now[2], now[3]);
        }
    } else if (p->pages == GUI_RASTER_PAGES - 1) {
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
