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

// Pack one floating window's tall, narrow patches per frame. The single upload
// and a VRAM copy per patch replace one guarded port transaction per scanline. Other
// clients still have the row path while this view is pinned by the draft.
static U32 packed_patch[8192];
static CoreResource patch_buffer;
static CoreView patch_view;
static class Pane *packed_client;

// The size of n patches packed side by side, each in its own columns of the shared rows, or stacked:
// then the result is true.
static Bool PackSize(I32 *rects, I32 n, I32 *width, I32 *height)
{
    I32 w = 0;
    I32 h = 0;
    for (I32 i = 0; i < n; i++) {
        w += rects[i * 4 + 2];
        h = rects[i * 4 + 3] > h ? rects[i * 4 + 3] : h;
    }
    // Stack short and tall patches when side-by-side packing
    // would upload mostly unused rows of the shorter one.
    I32 across = 0;
    I32 down = 0;
    for (I32 i = 0; i < n; i++) {
        across = rects[i * 4 + 2] > across ? rects[i * 4 + 2] : across;
        down += rects[i * 4 + 3];
    }
    Bool vertical = across * down < w * h;
    *width = vertical ? across : w;
    *height = vertical ? down : h;
    return vertical;
}

// Pack patches so that one upload carries them all; then copy each into the
// retained client image. The copy pins that image until the frame ends, so
// nothing may be uploaded to it directly afterwards.
static Bool PackParts(class Pane *p, I32 *rects, I32 n)
{
    I32 w;
    I32 h;
    Bool vertical = PackSize(rects, n, &w, &h);
    if (packed_client || h < 8 || w * h > sizeof(packed_patch)) {
        return false;
    }
    CoreSurface s = {0, w, h, w, 8, CORE_VRAM, 0, 0};
    CoreSurface old;
    if (patch_view && !core_view_info(display, patch_view, &old) &&
        (old.width != w || old.height != h)) {
        failure = core_drop_view(display, patch_view);
        patch_view = 0;
    }
    if (!failure && (!patch_view || core_view_info(display, patch_view, &old))) {
        failure = core_view(display, patch_buffer, &s, &patch_view);
    }
    I32 column = 0;
    for (I32 i = 0; i < n; i++) {
        I32 *r = rects + i * 4;
        U8 *src = p->surface + r[1] * p->surface_w + r[0];
        I32 offset = vertical ? column * w / 4 : column / 4;
        AevumRect part;
        aevum_rect_set(&part, packed_patch + offset, src, w, p->surface_w, r[2], r[3]);
        if (aevum_copy_rect(&part)) {
            failure = KERR_IO;
            return true;
        }
        column += vertical ? r[3] : r[2];
    }
    if (!failure) {
        failure = core_upload(display, patch_buffer, 0, (U8 *)packed_patch, w * h, NULL);
    }
    column = 0;
    for (I32 i = 0; i < n && !failure && ScreenDraft(); i++) {
        I32 *r = rects + i * 4;
        CoreRect from = {vertical ? 0 : column, vertical ? column : 0, r[2], r[3]};
        failure = draw_copy(&draft, p->image, r[0], r[1], patch_view, from, 0);
        column += vertical ? r[3] : r[2];
    }
    packed_client = p;
    return true;
}

// Floating windows retain even the portion outside the viewport.
static I32 UploadStride(class Pane *p)
{
    if (p->texture) {
        return p->surface_w;
    }
    return p->surface_w < p->w ? p->surface_w : p->w;
}

// Expand a patch {x, y, w, h} to enclosing words in its rows and clip it to
// the uploaded image. Returns whether anything is left.
static Bool UploadClip(class Pane *p, I32 *r)
{
    I32 stride = UploadStride(p);
    I32 height = p->surface_h < p->h - GUI_CELL_H ? p->surface_h : p->h - GUI_CELL_H;
    if (p->texture) {
        height = p->surface_h;
    }
    I32 right = (r[0] + r[2] + 3) & ~3;
    I32 end = r[1] + r[3];
    r[0] &= ~3;
    r[2] = (right < stride ? right : stride) - r[0];
    r[3] = (end < height ? end : height) - r[1];
    return r[2] > 0 && r[3] > 0;
}

// Uploads a clipped patch straight to the image: whole rows in one upload, otherwise a guarded
// upload for each row, which costs about a millisecond.
static U0 UploadRows(class Pane *p, I32 *r)
{
    I32 stride = UploadStride(p);
    CoreResource target = p->texture ? p->texture : pixels;
    U8 *src = p->surface + r[1] * p->surface_w + r[0];
    U32 offset = (p->texture ? 0 : p->image_offset) + r[1] * stride + r[0];
    if (r[2] == p->surface_w && !failure) {
        failure = core_upload(display, target, offset, src, r[2] * r[3], NULL);
        return;
    }
    for (I32 row = 0; row < r[3] && !failure; row++) {
        failure = core_upload(display, target, offset, src + row * p->surface_w, r[2], NULL);
        offset += stride;
    }
}

// Uploads the patches of a window with a texture, as many as fit in the frame's one packed upload.
// The others go first, because the packed copy pins the texture: whole rows, which are cheap
// anyway, then the patches of the fewest rows, and at last the rows of a single patch that is
// still too large.
static U0 UploadParts(class Pane *p, I32 *rects, I32 n)
{
    I32 w;
    I32 h;
    PackSize(rects, n, &w, &h);
    while (n && !failure && (packed_client || h < 8 || w * h > sizeof(packed_patch))) {
        I32 least = 0;
        for (I32 i = 0; i < n; i++) {
            if (rects[i * 4 + 2] == p->surface_w) {
                least = i;
                break;
            }
            if (rects[i * 4 + 3] < rects[least * 4 + 3]) {
                least = i;
            }
        }
        I32 *r = rects + least * 4;
        I32 fit = sizeof(packed_patch) / r[2];
        if (n == 1 && !packed_client && r[2] < p->surface_w && r[3] > fit && fit >= 8) {
            I32 rest[4] = {r[0], r[1] + fit, r[2], r[3] - fit};
            UploadRows(p, rest);
            r[3] = fit;
        } else {
            UploadRows(p, r);
            n--;
            memcpy(r, rects + n * 4, 4 * sizeof(I32));
        }
        PackSize(rects, n, &w, &h);
    }
    if (n && !failure) {
        PackParts(p, rects, n);
    }
}

// Only new damage crosses the upload port. A drawable has nothing in RAM to upload.
static U0 ScreenUpload(class Pane *p, I32 x, I32 y, I32 w, I32 h)
{
    I32 r[4] = {x, y, w, h};
    if (failure || !p->surface || !UploadClip(p, r)) {
        return;
    }
    if (p->texture && CompactDisplay() && r[2] < p->surface_w) {
        UploadParts(p, r, 1);
    } else {
        UploadRows(p, r);
    }
}

// A shared window's separate patches.
static U0 ScreenUploadParts(class Pane *p, I32 *parts, I32 n)
{
    I32 rects[GUI_PATCH_PARTS * 4];
    I32 kept = 0;
    for (I32 i = 0; i < n; i++) {
        memcpy(rects + kept * 4, parts + i * 4, 4 * sizeof(I32));
        if (UploadClip(p, rects + kept * 4)) {
            kept++;
        }
    }
    if (!p->surface) {
        return;
    }
    if (p->texture && CompactDisplay()) {
        UploadParts(p, rects, kept);
        return;
    }
    for (I32 i = 0; i < kept && !failure; i++) {
        UploadRows(p, rects + i * 4);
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
