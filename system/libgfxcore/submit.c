/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "storage.h"

/* A saved result, a running frame and a queued commit can all await publication.
 * Index by CORE fence because rejected G2 commits can leave gaps in device stamps. */
#define OUTSTANDING 3u
static CoreFence latest = 0x80000000u;
static CoreFence epoch_start = 0x80000000u;
static uint32_t stamps[OUTSTANDING];

void gc_expire_fences(void)
{
    epoch_start = latest;
}

Cons32DeviceStatus core_wait(CoreContext ctx, CoreFence fence, uint32_t event, uint32_t timeout_ms)
{
    if (!gc_context(ctx) || fence <= 0x80000000u || fence > latest ||
        (event != CORE_STARTED && event != CORE_PUBLISHED)) {
        return CONS32_DEVICE_INVALID;
    }
    if (fence <= epoch_start || gc_state.lost) {
        return CONS32_DEVICE_LOST;
    }
    if (latest - fence >= OUTSTANDING) {
        Cons32G2Frame state;
        return gc_result(g2_frame_status(&state));
    }
    return gc_result(g2_frame_wait(stamps[fence % OUTSTANDING], event, timeout_ms));
}

Cons32DeviceStatus gc_poll(CoreFence fence)
{
    if (!fence) {
        return CONS32_DEVICE_OK;
    }
    Cons32DeviceStatus status = core_wait(gc_state.id, fence, CORE_PUBLISHED, 0);
    return status == CONS32_DEVICE_PENDING ? CONS32_DEVICE_BUSY : status;
}

static uint32_t draft_cost(void)
{
    return gc_state.draft.edges + (gc_state.draft.bytes + 7u) / 8u;
}

Cons32DeviceStatus core_measure(CoreFrame *frame, CoreMeasure *out)
{
    if (!gc_frame(frame) || gc_in_bands() || !gc_buffer(out, sizeof(*out))) {
        return CONS32_DEVICE_INVALID;
    }
    const GcMark *d = &gc_state.draft;
    CoreMeasure measure = {d->words + 1, d->surfaces, d->slots,    d->commands,
                           d->bytes,     0,           draft_cost()};
    for (uint32_t i = 0; i < d->uploads; i++) {
        const GcUpload *u = &gc_state.upload[i];
        measure.upload_bytes += u->count * u->rows;
    }
    *out = measure;
    return CONS32_DEVICE_OK;
}

bool gc_fence_available(void)
{
    return latest != UINT32_MAX;
}

CoreFence gc_issue(uint32_t stamp, uint32_t cost)
{
    latest++;
    stamps[latest % OUTSTANDING] = stamp;
    gc_state.status.cost = cost;
    return latest;
}

Cons32DeviceStatus core_readback(CoreFrame *frame, uint32_t first, uint32_t bytes, void *out)
{
    uint32_t size = gc_state.draft.result_bytes;
    /* Only numerical passes may enter the job port. A frame can still
     * submit a mixed list, but a job would stop after earlier writes. */
    if (!gc_frame(frame) || gc_in_bands() || gc_state.draft.flips || !bytes ||
        gc_state.draft.compute_words != gc_state.draft.words ||
        first >= size || bytes > size - first || !gc_bytes(out, bytes)) {
        return CONS32_DEVICE_INVALID;
    }
    Cons32DeviceStatus status = gc_uploads();
    if (status == CONS32_DEVICE_OK) {
        status = gc_download(first, bytes, out);
    }
    if (status != CONS32_DEVICE_OK) {
        return gc_result(status);
    }
    gc_state.status.cost = draft_cost();
    gc_retire(0);
    frame->token = 0;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus core_submit(CoreFrame *frame, CoreFence *fence)
{
    if (!gc_frame(frame) || !gc_buffer(fence, sizeof(*fence)) || gc_in_bands()) {
        return CONS32_DEVICE_INVALID;
    }
    if (!gc_fence_available()) {
        return CONS32_DEVICE_NO_SPACE;
    }
    CoreStatus *s = &gc_state.status;
    s->list_words = 0;
    s->descriptor_words = 0;
    s->uploaded_bytes = 0;
    s->cost = 0;
    s->refusal = 0;
    s->index = 0;
    Cons32DeviceStatus status = gc_uploads();
    uint32_t stamp;
    if (status == CONS32_DEVICE_OK) {
        status = gc_flush(&stamp);
    }
    if (status != CONS32_DEVICE_OK) {
        return gc_result(status);
    }
    gc_issue(stamp, draft_cost());
    gc_retire(latest);
    frame->token = 0;
    *fence = latest;
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
