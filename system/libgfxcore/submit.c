/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "storage.h"
#include <cons32_g2_driver.h>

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

static bool valid_range(uint32_t first, uint32_t bytes, const void *out)
{
    uint32_t size = gc_state.draft.result_bytes;
    return bytes && first < size && bytes <= size - first && gc_bytes(out, bytes);
}

Cons32DeviceStatus core_job_start(CoreFrame *frame, CoreJob *job)
{
    if (!gc_frame(frame) || !gc_buffer(job, sizeof(*job)) || gc_in_bands() ||
        gc_state.draft.flips || !gc_state.draft.result_bytes ||
        gc_state.draft.compute_words != gc_state.draft.words) {
        return CONS32_DEVICE_INVALID;
    }
    gc_state.status.list_words = 0;
    gc_state.status.descriptor_words = 0;
    Cons32DeviceStatus status = gc_uploads();
    if (status == CONS32_DEVICE_OK) {
        status = gc_start_job();
    }
    if (status != CONS32_DEVICE_OK) {
        return gc_result(status);
    }
    gc_state.status.cost = draft_cost();
    /* Sealing the draft keeps its views pinned, including through stale
     * frame copies. A fresh guest handle cannot alias a recycled HW token. */
    frame->token = 0;
    *job = gc_state.token;
    return CONS32_DEVICE_OK;
}

static bool active_job(CoreContext ctx, CoreJob job)
{
    return gc_context(ctx) && gc_state.job && job == gc_state.token;
}

static Cons32DeviceStatus complete(Cons32DeviceStatus status)
{
    if (status != CONS32_DEVICE_OK) {
        gc_forget_bank();
    }
    gc_retire(0);
    return gc_result(status);
}

Cons32DeviceStatus core_job_poll(CoreContext ctx, CoreJob job)
{
    if (!active_job(ctx, job)) {
        return CONS32_DEVICE_INVALID;
    }
    Cons32DeviceStatus status = g2_driver_job_poll(gc_state.job);
    if (status == CONS32_DEVICE_REFUSED || status == CONS32_DEVICE_LOST) {
        return complete(status);
    }
    return status;
}

Cons32DeviceStatus core_job_finish(CoreContext ctx, CoreJob job, uint32_t first,
                                   uint32_t bytes, void *out)
{
    if (!active_job(ctx, job) || (bytes ? !valid_range(first, bytes, out) : (first || out))) {
        return CONS32_DEVICE_INVALID;
    }
    return complete(g2_driver_job_finish(gc_state.job, first, bytes, out, 2));
}

Cons32DeviceStatus core_job_dma(CoreContext ctx, CoreJob job, uint32_t first,
                                uint32_t bytes, void *out, uint32_t bank)
{
    if (!active_job(ctx, job) || bank > 1 || (bytes & 3u) ||
        !valid_range(first, bytes, out) || !gc_buffer(out, bytes)) {
        return CONS32_DEVICE_INVALID;
    }
    /* DMA bypasses the native data-stack homes. Use core_job_finish
     * for those destinations, as for byte tails and unaligned pointers. */
#ifdef __CONS32__
    uint32_t address = (uint32_t)out;
    if (address < __builtin_rdctx(3) && address + bytes > __builtin_rdctx(2)) {
        return CONS32_DEVICE_INVALID;
    }
#endif
    if (!gc_state.compact) {
        return CONS32_DEVICE_FAULT_UNAVAILABLE;
    }
    return complete(g2_driver_job_finish(gc_state.job, first, bytes, out, bank));
}

Cons32DeviceStatus core_readback(CoreFrame *frame, uint32_t first, uint32_t bytes, void *out)
{
    if (!gc_frame(frame) || !valid_range(first, bytes, out)) {
        return CONS32_DEVICE_INVALID;
    }
    CoreJob job;
    Cons32DeviceStatus status = core_job_start(frame, &job);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    return core_job_finish(gc_state.id, job, first, bytes, out);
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
