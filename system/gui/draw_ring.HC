/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The staging ring of the GPU path for draw lists (draw_gpu.HC). CORE refuses an upload to a
// resource the open draft already uses, so a list's commands wait in ring_ops while the pixels they
// copy are packed into ring_words. RingDrain uploads the packed rows once, into the next of
// RING_POOL scratch allocations, with the staged map of the list's text (dl_text.HC), then records
// the waiting commands in list order. The ring is
// packed in shelves: ring_x is the next free column of the shelf of ring_h rows at ring_y. A full
// draft is submitted ahead of the frame (GpuFlush), and once every allocation of the pool has
// been written the lists that read them are waited for before the first is written again.

#define RING_W 1024
#define RING_ROWS 64
#define RING_POOL 4
#define RING_OPS 256
#define GPU_FILL 0
#define GPU_COPY 1
#define GPU_KEY 2
#define GPU_TEXT 3
#define GPU_LINE 4

class RingOp {
    I32 op;        // GPU_FILL, GPU_COPY, GPU_KEY, GPU_TEXT or GPU_LINE
    I32 x, y;      // where in the image
    CoreRect rect; // the rectangle, of the image or of what it copies from; for a line, its end
    U32 value;     // the colour or the key
    Bool staged;   // its source is the ring
    CoreView from; // or this surface (pixmap_gpu.HC), or 0 for the image
};

static U32 ring_words[RING_W * RING_ROWS / 4];
static CoreResource ring_buffers[RING_POOL];
static CoreView ring_views[RING_POOL];
static I32 ring_next;
static CoreFence ring_fences[RING_POOL]; // the list draft that last read each allocation
static U32 ring_waits[RING_POOL];        // list_waits when that draft was submitted
static U32 ring_open;                    // the allocations the open draft reads
static I32 ring_x, ring_y, ring_h;
static class RingOp ring_ops[RING_OPS];
static I32 ring_count;

static Bool TextStaged();
static U0 TextUpload(I32 slot);
static U0 TextEmit(class RingOp *o, CoreView image);
static U0 TextDone();

// Submits the lists recorded so far ahead of the frame, which leaves the draft empty for more.
// Commits run in order, so the frame's own draft still copies what they drew.
static U0 GpuFlush()
{
    if (recording && !failure) {
        failure = core_submit(&draft, &list_fence);
        recording = failure != 0;
        for (I32 i = 0; i < RING_POOL && !failure; i++) {
            if (ring_open & 1u << i) {
                ring_fences[i] = list_fence;
                ring_waits[i] = list_waits;
            }
        }
        ring_open = failure ? ring_open : 0;
    }
}

// Waits for every list submitted, so the ring and the textures can be written again.
static U0 GpuSettle()
{
    GpuFlush();
    ListWait();
    ring_next = 0;
    ring_open = 0;
}

// One command into dst: 0, or the device's status.
static I32 GpuCall(class RingOp *o, CoreView dst, CoreView src)
{
    if (!ScreenDraft()) {
        return failure;
    }
    if (o->op == GPU_FILL) {
        return draw_fill(&draft, dst, o->rect, o->value, 0);
    }
    if (o->op == GPU_KEY) {
        return draw_key(&draft, dst, o->x, o->y, src, o->rect, o->value, 0);
    }
    if (o->op == GPU_LINE) {
        return draw_line(&draft, dst, o->x, o->y, o->rect.x, o->rect.y, o->value, 0);
    }
    return draw_copy(&draft, dst, o->x, o->y, src, o->rect, 0);
}

// As GpuCall, running the draft first when it is full. The ring's rows stay in VRAM meanwhile.
static U0 GpuEmit(class RingOp *o, CoreView dst, CoreView src)
{
    I32 status = GpuCall(o, dst, src);
    if (status == AEVUM_DEVICE_NO_SPACE) {
        GpuFlush();
        status = GpuCall(o, dst, src);
    }
    failure = failure ? failure : status;
}

// The next pool allocation. Each is written once until the lists that read it have run: one the
// open draft reads has the draft submitted and every list waited for (GpuSettle), and one a draft
// submitted since the last such wait read has that draft waited for alone, which a list submitted
// a few turns ago has long run. A failed wait marks the lists lost, as ListWait does, so their windows
// are exposed; a still-pending report, as for a fence too old for CORE to track, is not a failure.
static I32 RingSlot()
{
    I32 i = ring_next == RING_POOL ? 0 : ring_next;

    if (ring_open & 1u << i) {
        GpuSettle();
        i = 0;
    } else if (ring_fences[i] && ring_waits[i] == list_waits) {
        I32 status = core_wait(display, ring_fences[i], CORE_PUBLISHED, 1000);
        if (status < 0) {
            failure = failure ? failure : status;
            draft_lists = true;
        }
    }
    ring_fences[i] = 0;
    ring_open |= 1u << i;
    ring_next = i + 1;
    return i;
}

// Pool allocation i with the packed rows in it, or 0.
static CoreView RingUpload(I32 i)
{
    CoreSurface s = {0, RING_W, RING_ROWS, RING_W, 8, CORE_VRAM, 0, 0};
    CoreSurface info;
    U32 bytes = (ring_y + ring_h) * RING_W;

    if (!failure && (!ring_views[i] || core_view_info(display, ring_views[i], &info))) {
        failure = core_view(display, ring_buffers[i], &s, &ring_views[i]);
    }
    if (!failure) {
        failure = core_upload(display, ring_buffers[i], 0, (U8 *)ring_words, bytes, NULL);
    }
    return failure ? 0 : ring_views[i];
}

// Records the waiting commands into image, after the rows they copy.
static U0 RingDrain(CoreView image)
{
    Bool pixels = ring_y + ring_h != 0;
    CoreView view = 0;

    // Opens the draft first, so a failure in an upload still marks it as holding lists, and expose
    // follows when it is lost.
    if (pixels || TextStaged() || ring_count) {
        ScreenDraft();
    }
    if (pixels || TextStaged()) {
        I32 slot = RingSlot();
        view = pixels ? RingUpload(slot) : 0;
        if (TextStaged() && !failure) {
            TextUpload(slot);
        }
    }
    for (I32 i = 0; i < ring_count && !failure; i++) {
        class RingOp *o = &ring_ops[i];
        if (o->op == GPU_TEXT) {
            TextEmit(o, image);
        } else {
            GpuEmit(o, image, o->staged ? view : (o->from ? o->from : image));
        }
    }
    TextDone();
    ring_count = 0;
    ring_x = 0;
    ring_y = 0;
    ring_h = 0;
}

// A place in the ring for w columns and up to *h rows, which it lowers to the rows it has.
// Returns false when the ring is full.
static Bool RingPlace(I32 w, I32 *h, I32 *at_x, I32 *at_y)
{
    if (ring_x + w > RING_W || *h > ring_h) {
        ring_y += ring_h;
        ring_x = 0;
        ring_h = *h < RING_ROWS - ring_y ? *h : RING_ROWS - ring_y;
        if (ring_h <= 0) {
            ring_h = 0;
            return false;
        }
    }
    *h = *h < ring_h ? *h : ring_h;
    *at_x = ring_x;
    *at_y = ring_y;
    ring_x += w;
    return true;
}

static U0 RingPack(U8 *src, I32 stride, I32 w, I32 h, I32 at_x, I32 at_y)
{
    U32 *to = ring_words + (at_y * RING_W + at_x) / 4;
    for (I32 row = 0; row < h; row++) {
        __builtin_movew(to, (U32 *)src, w / 4);
        to += RING_W / 4;
        src += stride;
    }
}

// Adds a command to wait for the next RingDrain, which must have room for it.
static U0 RingQueue(I32 op, I32 x, I32 y, CoreRect rect, U32 value, Bool staged)
{
    class RingOp *o = &ring_ops[ring_count++];
    o->op = op;
    o->x = x;
    o->y = y;
    o->rect = rect;
    o->value = value;
    o->staged = staged;
    o->from = 0;
}

// A FILL, or a COPY within the image, in turn with the staged commands.
static U0 RingCommand(CoreView image, I32 op, I32 x, I32 y, CoreRect rect, U32 value)
{
    if (ring_count == RING_OPS) {
        RingDrain(image);
    }
    RingQueue(op, x, y, rect, value, false);
}

// Fills the box v (x0, y0, x1, y1) of the image through the ring from src, the pixel for its corner in
// rows of stride bytes that start on a word, in bands of the rows the ring has. GPU_KEY skips bytes
// equal to key.
static U0 RingStage(CoreView image, U8 *src, I32 stride, I32 *v, I32 op, U32 key)
{
    I32 skip = (U32)src & 3;
    I32 width = (skip + v[2] - v[0] + 3) & ~3;
    I32 y = v[1];
    while (y < v[3] && !failure) {
        I32 h = v[3] - y;
        I32 at_x;
        I32 at_y;
        if (ring_count == RING_OPS || !RingPlace(width, &h, &at_x, &at_y)) {
            RingDrain(image);
            continue;
        }
        RingPack(src - skip + (y - v[1]) * stride, stride, width, h, at_x, at_y);
        CoreRect rect = {at_x + skip, at_y, v[2] - v[0], h};
        RingQueue(op, v[0], y, rect, key, true);
        y += h;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
