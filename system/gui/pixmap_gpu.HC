/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Surfaces and shapes on the GPU path for draw lists (draw_gpu.HC). Video memory holds a copy of a
// pixmap (pixmap.HC) from the first list that draws it, and after a full-screen program has had the
// display the next one makes it again. The copies of the programs' pixmaps are the first to go when a
// window's picture does not fit (PictureTake). One that has no room is drawn from the GUI's own copy
// through the staging ring, so it always shows.

// Releases the video memory of freed pixmaps. One a list still to run uses goes another time.
static U0 PixmapsRelease()
{
    if (!pixmaps_gone) {
        return;
    }
    ListWait();
    pixmaps_gone = false;
    for (I32 i = 1; i < PIXMAPS; i++) {
        if (!pixmaps[i].id && pixmap_vram[i]) {
            if (core_release(display, pixmap_vram[i])) {
                pixmaps_gone = true;
            } else {
                pixmap_vram[i] = 0;
                pixmap_views[i] = 0;
            }
        }
    }
}

// Gives up the video memory of every pixmap but the stock icons', whose room was made at the start.
// Every list has run.
static U0 PixmapsYield()
{
    I32 count = 0;

    for (I32 i = 1; i < PIXMAPS; i++) {
        if (pixmap_vram[i] && !core_release(display, pixmap_vram[i])) {
            pixmap_vram[i] = 0;
            pixmap_views[i] = 0;
            count++;
        }
    }
    if (count) {
        "GUI surfaces dropped %d\n", count;
    }
}

static I32 PixmapUpload(I32 i)
{
    DlSurface *s = &pixmaps[i];
    return core_upload(display, pixmap_vram[i], 0, (U8 *)s->pixels, s->stride * s->height, NULL);
}

// The view of pixmap i's copy in video memory, made if need be, or 0 when it has no room there or the
// device failed.
static CoreView PixmapView(I32 i)
{
    DlSurface *s = &pixmaps[i];
    CoreSurface image = {0, s->width, s->height, s->stride, 8, CORE_VRAM, 0, 0};
    CoreSurface info;

    if (!failure && !pixmap_vram[i]) {
        I32 status = core_alloc(display, CORE_VRAM, s->stride * s->height, 0, &pixmap_vram[i]);
        if (status) {
            pixmap_vram[i] = 0;
            failure = status == AEVUM_DEVICE_NO_SPACE ? 0 : status;
            return 0;
        }
        pixmap_views[i] = 0;
    }
    if (!failure && (!pixmap_views[i] || core_view_info(display, pixmap_views[i], &info))) {
        failure = core_view(display, pixmap_vram[i], &image, &pixmap_views[i]);
        pixmap_stale[i] = true;
    }
    if (!failure && pixmap_stale[i]) {
        if (PixmapUpload(i)) {
            // Lists still to run draw the old copy, as after a theme change.
            GpuSettle();
            failure = failure ? failure : PixmapUpload(i);
        }
        pixmap_stale[i] = failure != 0;
    }
    return failure ? 0 : pixmap_views[i];
}

// SURFACE id sx sy w h dx dy key, of a surface owner may draw.
static U0 GpuSurface(class GpuRun *r, U32 *c)
{
    const DlSurface *s = dl_surface_find(pixmaps, PIXMAPS, r->p->events, c[1]);
    I32 at[4];
    I32 v[4];

    if (s == NULL || !dl_surface_part(s, c, at) || !GpuVisible(r, at[0], at[1], at[2] - at[0], at[3] - at[1], v)) {
        return;
    }
    I32 op = c[8] == DL_OPAQUE ? GPU_COPY : GPU_KEY;
    CoreRect from = {v[0] - (I32)c[6] + (I32)c[2], v[1] - (I32)c[7] + (I32)c[3], v[2] - v[0], v[3] - v[1]};
    CoreView view = PixmapView(s - pixmaps);
    TextTouch(v);
    if (view) {
        RingCommand(r->p->image, op, v[0], v[1], from, c[8]);
        ring_ops[ring_count - 1].from = view;
    } else {
        RingStage(r->p->image, (U8 *)s->pixels + from.y * s->stride + from.x, s->stride, v, op, c[8]);
    }
}

// A line that the clip leaves whole is the device's own. Every other shape, and a line that is cut or
// straight, is filled as the rectangles the software executor fills (system/drawlist/shape.c).
static U0 GpuShape(class GpuRun *r, U32 *c)
{
    CoreView image = r->p->image;
    DlShape s;
    I32 at[4];
    I32 v[4];

    if ((c[0] & 0xFFFF) == DL_LINE && c[1] != c[3] && c[2] != c[4]) {
        I32 *p = (I32 *)c + 1;
        I32 x = p[0] < p[2] ? p[0] : p[2];
        I32 y = p[1] < p[3] ? p[1] : p[3];
        I32 right = p[0] + p[2] - x + 1;
        I32 bottom = p[1] + p[3] - y + 1;
        if (x >= r->clip[0] && y >= r->clip[1] && right <= r->clip[2] && bottom <= r->clip[3] &&
            GpuVisible(r, x, y, right - x, bottom - y, v)) {
            CoreRect end = {p[2], p[3], 0, 0};
            TextTouch(v);
            RingCommand(image, GPU_LINE, p[0], p[1], end, c[5]);
            return;
        }
    }
    dl_shape_begin(&s, c, r->clip);
    while (!failure && dl_shape_next(&s, at)) {
        if (GpuVisible(r, at[0], at[1], at[2], at[3], v)) {
            CoreRect rect = {at[0], at[1], at[2], at[3]};
            TextTouch(v);
            RingCommand(image, GPU_FILL, 0, 0, rect, (c[0] & 0xFFFF) == DL_TRIANGLE ? c[7] : c[5]);
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
