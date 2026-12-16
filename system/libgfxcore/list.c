/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "storage.h"

#include <string.h>

#define LISTS 4u

/* Snapshot only the live prefix. A later append cannot overwrite it. A context
 * change or another recording may require restoring it to the CPU draft bank. */
typedef struct {
    CoreList id;
    GcMark prefix;
    GcBank bank;
    uint32_t checks, base_cost;
    CoreView surface[GC_SURFACES + 4u];
    GcView *views[GC_SURFACES + 4u];
    GcAllocation *resources[GC_SURFACES + 1u];
    uint8_t slots[GC_DESCRIPTORS];
    uint16_t lengths[GC_DESCRIPTORS];
    GcSceneSource source;
    GcNotice notice;
    GcSpan span;
    uint32_t revision, width, height, rows;
    uint32_t scroll[2];
} Prepared;

static Prepared lists[LISTS];
static Prepared *active;
static CoreList resident, installed;
/* Keep the successful contribution's layout even if a later attempted draw
 * of the same scene at another size runs out of slots and rolls back. */
static GcSceneSource scene;
static uint32_t scroll_slots[2], scene_width, scene_height, scene_rows, scene_cost;
static uint32_t scenes;

void gc_new_draft(void)
{
    resident = 0;
    active = NULL;
    scenes = 0;
}

void gc_clear_lists(void)
{
    gc_new_draft();
    installed = 0;
    for (uint32_t i = 0; i < LISTS; i++) {
        lists[i].id = 0;
    }
}

void gc_note_scene(const GcSceneSource *source)
{
    scenes++;
    if (source) {
        scene = *source;
        scroll_slots[0] = source->scroll[0]->slot;
        scroll_slots[1] = source->scroll[1]->slot;
        scene_width = source->batch->width;
        scene_height = source->batch->height;
        scene_rows = source->batch->rows;
        scene_cost = source->batch->total;
    } else {
        scene.batch = NULL;
    }
}

static Prepared *lookup(CoreList id)
{
    for (uint32_t i = 0; i < LISTS; i++) {
        if (lists[i].id == id) {
            return &lists[i];
        }
    }
    return NULL;
}

Cons32DeviceStatus core_drop_list(CoreContext ctx, CoreList id)
{
    Prepared *list = lookup(id);
    if (!id || !list || !gc_context(ctx)) {
        return CONS32_DEVICE_INVALID;
    }
    if (gc_state.token && active == list) {
        return CONS32_DEVICE_BUSY;
    }
    list->id = 0;
    return CONS32_DEVICE_OK;
}

static void copy_bank(GcBank *dst, const GcBank *src, const GcMark *d)
{
    memcpy(dst->list, src->list, 4 * d->words);
    memcpy(dst->data + 1, src->data + 1, 64 * d->surfaces);
    memcpy(dst->data + 32, src->data + 32, 64 * d->slots);
    memcpy(dst->length + 32, src->length + 32, d->slots);
}

/* An occluded layer has no surface slot but its map must still be live. */
static bool check_input(Prepared *list, CoreView view)
{
    if (!view) {
        return true;
    }
    for (uint32_t i = 1; i <= list->checks; i++) {
        if (list->surface[i] == view) {
            return true;
        }
    }
    uint32_t i = ++list->checks;
    list->surface[i] = view;
    list->views[i] = gc_lookup(view);
    return list->views[i] != NULL;
}

static void capture_scene(Prepared *list)
{
    GcSpriteBatch *batch = scene.batch;
    list->source = scene;
    list->notice = gc_state.notice[0];
    list->revision = batch->revision;
    for (uint32_t i = 0; i < 2; i++) {
        list->scroll[i] = scroll_slots[i];
    }
    if (batch->count) {
        list->span = gc_state.spans[0];
        list->width = scene_width;
        list->height = scene_height;
        list->rows = scene_rows;
        /* Replay charges the current batch against the fixed prefix. */
        list->prefix.edges -= scene_cost;
    }
}

Cons32DeviceStatus core_compile(CoreFrame *frame, CoreList *out)
{
    GcMark *d = &gc_state.draft;
    if (!gc_frame(frame) || !gc_buffer(out, sizeof(*out)) || gc_in_bands() || active ||
        d->uploads || d->borrows || scenes > 1 || d->hooks != scenes || (scenes && !scene.batch)) {
        return CONS32_DEVICE_INVALID;
    }
    Prepared *list = lookup(0);
    if (list) {
        list->id = gc_gen();
    }
    if (!list || !list->id) {
        gc_shortage(CORE_POOL, 1, 0);
        return CONS32_DEVICE_NO_SPACE;
    }
    list->prefix = *d;
    copy_bank(&list->bank, &gc_state.bank, d);
    memcpy(list->surface + 1, gc_state.surface + 1, 4 * d->surfaces);
    for (uint32_t i = 1; i <= d->surfaces; i++) {
        GcView *view = gc_lookup(list->surface[i]);
        list->views[i] = view;
        list->resources[i] = view->resource ? gc_allocation(view->resource) : NULL;
    }
    memcpy(list->slots, gc_state.constant_slots, d->constants);
    memcpy(list->lengths, gc_state.lengths, d->constants * sizeof(list->lengths[0]));
    list->checks = d->surfaces;
    if (scenes) {
        for (uint32_t i = 0; i < 3; i++) {
            if (!check_input(list, scene.scroll[0]->surfaces[i])) {
                list->id = 0;
                return CONS32_DEVICE_INVALID;
            }
        }
        capture_scene(list);
    }
    /* Only sprite dispatch costs vary on exact replay. The prefix already
     * includes the commands, transfers and rounded VRAM charge. */
    list->base_cost = list->prefix.edges + (list->prefix.bytes + 7u) / 8u;
    *out = list->id;
    return CONS32_DEVICE_OK;
}

/* Views are immutable and generation checked. A released allocation also
 * withdraws all of its views. A scene owns its CPU records until detach. */
static bool valid(const Prepared *list)
{
    if (list->prefix.hooks) {
        const GcSpriteBatch *batch = list->source.batch;
        if (batch->owner != list->notice.id || batch->revision != list->revision) {
            return false;
        }
    }
    for (uint32_t i = 1; i <= list->checks; i++) {
        if (list->views[i]->id != list->surface[i]) {
            return false;
        }
    }
    return true;
}

static void restore(const Prepared *list)
{
    const GcMark *d = &list->prefix;
    copy_bank(&gc_state.bank, &list->bank, d);
    memcpy(gc_state.surface + 1, list->surface + 1, 4 * d->surfaces);
    memcpy(gc_state.constant_slots, list->slots, d->constants);
    memcpy(gc_state.lengths, list->lengths, d->constants * sizeof(list->lengths[0]));
    if (d->batches) {
        gc_state.spans[0] = list->span;
    }
    resident = list->id;
}

static void scrolls(const Prepared *list)
{
    for (uint32_t i = 0; i < 2; i++) {
        if (list->scroll[i]) {
            gc_state.bank.data[list->scroll[i]][0] = list->source.scroll[i]->scroll;
        }
    }
}

Cons32DeviceStatus core_begin_list(CoreContext ctx, CoreList id, CoreFrame *frame)
{
    if (!id) {
        return core_begin(ctx, frame);
    }
    Prepared *list = lookup(id);
    if (!list || !gc_context(ctx) || !gc_buffer(frame, sizeof(*frame)) || !valid(list)) {
        return CONS32_DEVICE_INVALID;
    }
    CoreFrame next;
    Cons32DeviceStatus status = gc_open_draft(ctx, &next);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (resident != id) {
        restore(list);
    }
    active = list;
    gc_state.draft = list->prefix;
    scenes = list->prefix.hooks;
    if (scenes) {
        gc_state.notice[0] = list->notice;
        *list->source.frozen = true;
        scrolls(list);
        if (list->prefix.batches) {
            status = gc_recharge(list->source.batch, list->width, list->height, list->rows);
            if (status != CONS32_DEVICE_OK) {
                gc_retire(0);
                return status;
            }
        }
    }
    *frame = next;
    return CONS32_DEVICE_OK;
}

/* Only reuse the installed shape after a successful commit of this exact
 * prefix. Any appended commands take the ordinary bank comparison path. */
static CoreList exact(void)
{
    return active && active->prefix.words == gc_state.draft.words &&
                   active->prefix.slots == gc_state.draft.slots &&
                   active->prefix.surfaces == gc_state.draft.surfaces
               ? active->id
               : 0;
}

bool gc_exact_list(void)
{
    return installed && installed == exact();
}

void gc_accept_list(bool accepted)
{
    installed = accepted ? exact() : 0;
}

uint32_t gc_scroll_slot(uint32_t index)
{
    return active->prefix.hooks ? active->scroll[index] : 0;
}

static bool ready(const Prepared *list)
{
    if (!list->prefix.batches) {
        return true;
    }
    const GcSpriteBatch *batch = list->source.batch;
    return !batch->replacements && batch->width == list->width && batch->height == list->height &&
           batch->rows == list->rows && batch->cycles == 2 && !batch->table;
}

static Cons32DeviceStatus submit_draft(CoreContext ctx, CoreList id, CoreFence *fence)
{
    CoreFrame frame;
    Cons32DeviceStatus status = core_begin_list(ctx, id, &frame);
    if (status == CONS32_DEVICE_OK) {
        status = core_submit(&frame, fence);
        if (status != CONS32_DEVICE_OK && gc_state.token) {
            core_discard(&frame);
        }
    }
    return status;
}

/* The caller cannot append or edit during this synchronous call. No live
 * draft, upload or borrowed view needs a completion callback on the hot path. */
Cons32DeviceStatus core_submit_list(CoreContext ctx, CoreList id, CoreFence *fence)
{
    if (!gc_context(ctx) || !id || !gc_buffer(fence, sizeof(*fence))) {
        return CONS32_DEVICE_INVALID;
    }
    if (gc_state.token) {
        return CONS32_DEVICE_BUSY;
    }
    Prepared *list = lookup(id);
    if (!list || !valid(list)) {
        return CONS32_DEVICE_INVALID;
    }
    if (!gc_fence_available()) {
        return CONS32_DEVICE_NO_SPACE;
    }
    if (installed != id || resident != id || !ready(list)) {
        return submit_draft(ctx, id, fence);
    }
    memset(&gc_state.status, 0, sizeof(gc_state.status));
    GcSpriteBatch *batch = NULL;
    if (list->prefix.hooks) {
        batch = list->source.batch;
        scrolls(list);
    }
    uint32_t stamp;
    Cons32DeviceStatus status =
        gc_repeat(batch, list->span.first, list->prefix.flips, list->base_cost, &stamp);
    if (status != CONS32_DEVICE_OK) {
        return gc_result(status);
    }
    CoreFence issued = gc_issue(stamp, list->base_cost + (list->prefix.batches ? batch->total : 0));
    for (uint32_t i = 1; i <= list->prefix.surfaces; i++) {
        list->views[i]->last = issued;
        if (list->resources[i]) {
            list->resources[i]->last = issued;
        }
    }
    if (batch) {
        batch->changed = 0;
        batch->run = 0;
    }
    *fence = issued;
    return CONS32_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
