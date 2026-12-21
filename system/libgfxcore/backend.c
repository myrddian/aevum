/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "scene.h"
#include "storage.h"

#include <cons32_g2_driver.h>
#include <string.h>

/* Only a successful submission advances the cache. On any failed write, invalidate all
 * cached words. Keep the high-water surface count so a retry after rollback also
 * withdraws every possibly live surface in the working bank. */
static GcBank installed;
static uint32_t surfaces, list_words, descriptors;
static Cons32G2Patch patches[256];
static uint32_t pending;

/* Sprite ranges follow append order in both banks. A mark rollback truncates
 * the ranges with the rest of the draft. Scene IDs are unique for the lifetime
 * of this process and the size of each scene's reserved batch is immutable. */
typedef struct {
    uint32_t owner, first, word;
} InstalledSpan;

static InstalledSpan prior_spans[GC_DESCRIPTORS];
static uint32_t prior_count;

Cons32DeviceStatus gc_reserve_sprites(const GcSpriteBatch *batch)
{
    GcMark *draft = &gc_state.draft;
    uint32_t room = GC_DESCRIPTORS - draft->slots;
    if (batch->count > room) {
        gc_shortage(CORE_DESCRIPTOR, batch->count, room);
        return CONS32_DEVICE_NO_SPACE;
    }
    /* ENDB and END must both fit. Every batch consumes at least one slot. */
    room = GC_LIST - 2u - draft->words;
    if (batch->count > room) {
        gc_shortage(CORE_LIST, batch->count, room);
        return CONS32_DEVICE_NO_SPACE;
    }
    GcSpan *span = &gc_state.spans[draft->batches++];
    span->batch = batch;
    span->first = 32u + draft->slots;
    span->word = draft->words;
    draft->slots += batch->count;
    draft->words += batch->count;
    return CONS32_DEVICE_OK;
}

static bool stable(uint32_t i)
{
    return i < prior_count && prior_spans[i].owner == gc_state.spans[i].batch->owner &&
           prior_spans[i].first == gc_state.spans[i].first;
}

void gc_backend_reset(void)
{
    /* Raw begin withdrew 3..31. Slots 1 and 2 may contain display pages. */
    gc_clear_lists();
    surfaces = 2;
    list_words = 0;
    descriptors = 0;
    prior_count = 0;
}

static Cons32DeviceStatus list_range(uint32_t i, uint32_t end)
{
    uint32_t *list = gc_state.bank.list;
    while (i < end) {
        if (i < list_words && installed.list[i] == list[i]) {
            i++;
            continue;
        }
        uint32_t first = i;
        do {
            i++;
        } while (i < end && (i >= list_words || installed.list[i] != list[i]));
        /* Coalesce nearby changes in the same guarded 16-word transfer.
         * Stop at the last changed word or the next retained sprite span. */
        if (gc_state.compact && i - first < 16u) {
            for (uint32_t j = i + 1u; j < end && j < first + 16u; j++) {
                if (j >= list_words || installed.list[j] != list[j]) {
                    i = j + 1u;
                }
            }
        }
        uint32_t count = i - first;
        Cons32DeviceStatus status = g2_driver_words(first, list + first, count);
        if (status != CONS32_DEVICE_OK) {
            return status;
        }
        memcpy(installed.list + first, list + first, 4u * count);
        gc_state.status.list_words += count;
    }
    return CONS32_DEVICE_OK;
}

/* Leave unchanged runs of DRAWD words in the working bank. Materialize the
 * sequence only if it moved, changed scene or lost its installed image. */
static Cons32DeviceStatus flush_list(void)
{
    uint32_t start = 0;
    uint32_t end = gc_state.draft.words;
    gc_state.bank.list[end] = 0; /* END */
    for (uint32_t i = 0; i < gc_state.draft.batches; i++) {
        const GcSpan *span = &gc_state.spans[i];
        if (stable(i) && prior_spans[i].word == span->word) {
            Cons32DeviceStatus status = list_range(start, span->word);
            if (status != CONS32_DEVICE_OK) {
                return status;
            }
            start = span->word + span->batch->count;
        } else {
            for (uint32_t j = 0; j < span->batch->count; j++) {
                gc_state.bank.list[span->word + j] = 0x21000000u | (span->first + j);
            }
        }
    }
    return list_range(start, end + 1u);
}

static Cons32DeviceStatus flush_patches(void)
{
    if (pending == 0) {
        return CONS32_DEVICE_OK;
    }
    Cons32DeviceStatus status = g2_driver_patch(patches, pending);
    if (status == CONS32_DEVICE_OK) {
        gc_state.status.descriptor_words += pending;
        pending = 0;
    }
    return status;
}

static Cons32DeviceStatus whole_slot(uint32_t slot, uint32_t n)
{
    uint32_t *words = gc_state.bank.data[slot];
    if (n < 16u) {
        memset(words + n, 0, 4u * (16u - n));
    }
    Cons32DeviceStatus status = g2_driver_slot(slot, words);
    if (status == CONS32_DEVICE_OK) {
        memcpy(installed.data[slot], words, 64);
        gc_state.status.descriptor_words += 16;
    }
    return status;
}

static Cons32DeviceStatus flush_surfaces(void)
{
    uint32_t count = gc_state.draft.surfaces;
    uint32_t prior = surfaces;
    if (count > surfaces) {
        surfaces = count;
    }
    for (uint32_t i = 1; i <= surfaces; i++) {
        uint32_t n = i <= count ? 4u : 0u;
        if (descriptors && i <= prior && n &&
            memcmp(gc_state.bank.data[i], installed.data[i], 16) == 0) {
            continue;
        }
        Cons32DeviceStatus status = whole_slot(i, n);
        if (status != CONS32_DEVICE_OK) {
            return status;
        }
    }
    surfaces = count;
    return CONS32_DEVICE_OK;
}

/* A reset or changed length needs a whole slot. Compact can patch all
 * 16 words in one VxD call. The reference path switches after four.
 * Short patches, including bulk sprite movements, share one guarded batch. */
static Cons32DeviceStatus flush_descriptor(uint32_t slot)
{
    uint32_t n = gc_state.bank.length[slot];
    uint32_t *data = gc_state.bank.data[slot];
    uint32_t *old = installed.data[slot];
    if (slot >= descriptors || installed.length[slot] != n) {
        installed.length[slot] = (uint8_t)n;
        return whole_slot(slot, n);
    }
    uint32_t start = pending;
    for (uint32_t i = 0; i < n; i++) {
        if (data[i] != old[i]) {
            if (pending == start + (gc_state.compact ? 16u : 4u)) {
                pending = start;
                return whole_slot(slot, n);
            }
            Cons32G2Patch *patch = &patches[pending++];
            patch->slot = slot;
            patch->word = i;
            patch->value = data[i];
            old[i] = data[i];
        }
    }
    return pending > (gc_state.compact ? 240u : 252u) ? flush_patches() : CONS32_DEVICE_OK;
}

/* Position-only edits share the installed shape. Keep the shadow coherent
 * for the next ordinary draft and for repeated edits back to the old XY. */
static void position(uint32_t slot, uint32_t xy)
{
    if (installed.data[slot][0] != xy) {
        Cons32G2Patch *patch = &patches[pending++];
        patch->slot = slot;
        patch->word = 0;
        patch->value = xy;
        installed.data[slot][0] = xy;
    }
}

static Cons32DeviceStatus flush_batch(uint32_t i)
{
    const GcSpan *span = &gc_state.spans[i];
    const GcSpriteBatch *batch = span->batch;
    bool reuse = stable(i);
    uint32_t count = reuse ? batch->changed : batch->count;
    for (uint32_t j = 0; j < count; j++) {
        uint32_t index = reuse ? (batch->run ? batch->run - 1 + j : batch->dirty[j]) : j;
        uint32_t slot = span->first + index;
        if (reuse && (batch->run || !batch->replaced[index])) {
            position(slot, batch->records[4 * index]);
            if (pending > (gc_state.compact ? 240u : 252u)) {
                Cons32DeviceStatus status = flush_patches();
                if (status != CONS32_DEVICE_OK) {
                    return status;
                }
            }
            continue;
        }
        memcpy(gc_state.bank.data[slot], batch->records + 4 * index, 16);
        gc_state.bank.length[slot] = 4;
        Cons32DeviceStatus status = flush_descriptor(slot);
        if (status != CONS32_DEVICE_OK) {
            return status;
        }
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus flush_descriptors(uint32_t end)
{
    uint32_t next = 0;
    uint32_t i = 32;
    while (i < end) {
        Cons32DeviceStatus status;
        if (next < gc_state.draft.batches && gc_state.spans[next].first == i) {
            status = flush_batch(next);
            i += gc_state.spans[next].batch->count;
            next++;
        } else {
            status = flush_descriptor(i);
            i++;
        }
        if (status != CONS32_DEVICE_OK) {
            return status;
        }
    }
    return CONS32_DEVICE_OK;
}

static void patch_scrolls(void)
{
    for (uint32_t i = 0; i < 2; i++) {
        uint32_t slot = gc_scroll_slot(i);
        if (slot) {
            position(slot, gc_state.bank.data[slot][0]);
        }
    }
}

static Cons32DeviceStatus finish(Cons32DeviceStatus status, uint32_t flips, uint32_t *stamp)
{
    if (status == CONS32_DEVICE_OK) {
        uint32_t written;
        status = g2_driver_patch_commit(patches, pending, flips, stamp, &written);
        gc_state.status.descriptor_words += written;
        if (status == CONS32_DEVICE_INVALID) {
            g2_raw_result(&gc_state.status.refusal, &gc_state.status.index, NULL);
            status = CONS32_DEVICE_REFUSED;
        }
    }
    if (status != CONS32_DEVICE_OK) {
        gc_forget_bank();
    }
    return status;
}

/* An exact installed list with only XY edits fits in one patch queue:
 * two scrolls plus at most 128 sprites. Price and patch in one traversal.
 * Until the total fits the frame budget, every change is confined to CPU memory. */
Cons32DeviceStatus gc_repeat(GcSpriteBatch *batch, uint32_t first, uint32_t flips,
                             uint32_t base_cost, uint32_t *stamp)
{
    pending = 0;
    if (batch) {
        patch_scrolls();
        uint32_t total = batch->total;
        Cons32G2Patch *patch = patches + pending;
        uint32_t run = batch->run;
        for (uint32_t j = 0; j < batch->changed; j++) {
            uint32_t index = run ? run - 1 + j : batch->dirty[j];
            uint32_t xy = batch->records[4 * index];
            uint32_t slot = first + index;
            GcMotion *m = &batch->motion[index];
            uint32_t cost = xy - m->y < m->range ? (xy & 3u ? m->shifted : m->aligned)
                                                 : gc_motion_cost(batch, index);
            total += cost - m->cost;
            m->cost = cost;
            if (installed.data[slot][0] != xy) {
                installed.data[slot][0] = xy;
                patch->slot = slot;
                patch->word = 0;
                patch->value = xy;
                patch++;
            }
        }
        pending = (uint32_t)(patch - patches);
        batch->total = total;
        if (total > GC_COST_MAX - base_cost) {
            gc_shortage(CORE_COST, total, GC_COST_MAX - base_cost);
            return finish(CONS32_DEVICE_NO_SPACE, flips, stamp);
        }
    }
    return finish(CONS32_DEVICE_OK, flips, stamp);
}

static Cons32DeviceStatus prepare(void)
{
    pending = 0;
    uint32_t end = 32u + gc_state.draft.slots;
    Cons32DeviceStatus status;
    if (gc_exact_list()) {
        patch_scrolls();
        status = gc_state.draft.batches ? flush_batch(0) : CONS32_DEVICE_OK;
    } else {
        status = flush_list();
        if (status == CONS32_DEVICE_OK) {
            status = flush_surfaces();
        }
        if (status == CONS32_DEVICE_OK) {
            status = flush_descriptors(end);
        }
    }
    return status;
}

void gc_forget_bank(void)
{
    descriptors = 0;
    list_words = 0;
    prior_count = 0;
    gc_accept_list(false);
}

Cons32DeviceStatus gc_start_job(void)
{
    Cons32DeviceStatus status = g2_driver_pp_check(3);
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    status = prepare();
    if (status == CONS32_DEVICE_OK) {
        status = flush_patches();
    }
    if (status == CONS32_DEVICE_OK) {
        status = g2_driver_job_start(&gc_state.job);
    }
    if (status != CONS32_DEVICE_OK) {
        gc_forget_bank();
        return status;
    }
    /* The job reads the working bank in place. Retain unchanged tails
     * of a longer preceding frame, but invalidate sprite shortcuts.
     * Surface slots were explicitly withdrawn by flush_surfaces. */
    uint32_t end = 32u + gc_state.draft.slots;
    uint32_t words = gc_state.draft.words + 1u;
    if (descriptors < end) {
        descriptors = end;
    }
    if (list_words < words) {
        list_words = words;
    }
    prior_count = 0;
    gc_accept_list(false);
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus gc_flush(uint32_t *stamp)
{
    uint32_t end = 32u + gc_state.draft.slots;
    Cons32DeviceStatus status = finish(prepare(), gc_state.draft.flips, stamp);
    if (status == CONS32_DEVICE_OK) {
        gc_accept_list(true);
        descriptors = end;
        list_words = gc_state.draft.words + 1u;
        prior_count = gc_state.draft.batches;
        for (uint32_t i = 0; i < prior_count; i++) {
            prior_spans[i].owner = gc_state.spans[i].batch->owner;
            prior_spans[i].first = gc_state.spans[i].first;
            prior_spans[i].word = gc_state.spans[i].word;
        }
    }
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
