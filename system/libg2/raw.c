/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include <cons32_g2_driver.h>

/* Raw list mode (spec/abi/libg2-v1.md#raw-list-mode): the program writes raw words of the
 * command-list ISA to all 1,024 list words and to descriptor slots 1 to 254. The library keeps
 * slot 0, the frame descriptor, whose flip bits a commit sets, and slot 255. Every device write is
 * in a guarded span. The commit is the library's own: the shared commit span arms gates in list
 * words that are the program's here. */

#define LIST_WORDS 1024u
#define FIRST_FREE_SLOT (G2_RAW_NAMING_SLOTS + 1u)
#define LAST_SLOT 254u
#define RUN_WORDS 16u
#define FLIPS (CONS32_G2_RAW_FLIP_RASTER | CONS32_G2_RAW_FLIP_SCENE)
#define RESULT_INDEX_SHIFT 16u
#define RESULT_INDEX_MASK 0x3ffu
#define RESULT_CODE_MASK 0xffu

/* The session's test, then raw mode. */
static Cons32DeviceStatus raw_access(void)
{
    Cons32DeviceStatus status = g2_access();

    return status == CONS32_DEVICE_OK && !g2_state.raw ? CONS32_DEVICE_INVALID : status;
}

/* Surface slots 3 to 31 withdrawn (word 3 zero), a guarded span for each 16: what an owner part or
 * an earlier session left there would otherwise keep its upload locks unseen by g2_raw_names. */
static Cons32DeviceStatus surfaces_withdraw(void)
{
    Cons32DeviceStatus status = CONS32_DEVICE_OK;

    for (uint32_t slot = GFX2_SLOT_OWNER_SURFACES;
         slot <= G2_RAW_NAMING_SLOTS && status == CONS32_DEVICE_OK; slot += RUN_WORDS) {
        uint32_t enabled = g2_guard_begin(&status);
        for (uint32_t i = slot; status == CONS32_DEVICE_OK && i < slot + RUN_WORDS &&
                                i <= G2_RAW_NAMING_SLOTS; i++) {
            CONS32_GFX2_SLOT(i)[3] = 0;
        }
        g2_guard_end(enabled);
    }
    return status;
}

/* The list bank zeroed, so an unwritten list is END, a guarded span for each 16 words, and
 * surface slots 3 to 31 withdrawn. */
Cons32DeviceStatus g2_raw_begin(void)
{
    static const uint32_t zero[RUN_WORDS] = {0};
    Cons32DeviceStatus status = g2_access();

    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (g2_state.raw || SceneLessee() != 0) {
        return CONS32_DEVICE_BUSY;
    }
    status = g2_wait_published(gfx2_state.issued);
    g2_shadow_invalidate(); /* the list words go to zero, and a failed span may stop midway */
    for (uint32_t first = 0; first < LIST_WORDS && status == CONS32_DEVICE_OK;
         first += RUN_WORDS) {
        status = g2_copy_words(CONS32_GFX2_LIST + first, zero, RUN_WORDS);
    }
    if (status == CONS32_DEVICE_OK) {
        status = surfaces_withdraw();
    }
    if (status == CONS32_DEVICE_OK) {
        g2_raw_named_reset();
        g2_state.writable = false;
        g2_state.raw = true;
    }
    return status;
}

Cons32DeviceStatus g2_raw_words(uint32_t first, const uint32_t *words, uint32_t count)
{
    Cons32DeviceStatus status = raw_access();

    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (count > LIST_WORDS || first > LIST_WORDS - count ||
        (count != 0 && !g2_word_buffer(words, count * 4u))) {
        return CONS32_DEVICE_INVALID;
    }
    return g2_driver_words(first, words, count);
}

Cons32DeviceStatus g2_raw_slot(uint32_t slot, const uint32_t *words)
{
    Cons32DeviceStatus status = raw_access();

    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (slot == 0 || slot > LAST_SLOT ||
        !g2_word_buffer(words, CONS32_GFX2_SLOT_WORDS * sizeof(uint32_t))) {
        return CONS32_DEVICE_INVALID;
    }
    return g2_driver_slot(slot, words);
}

/* Bind a checked view. A LOAD can warm the cache but never supplies its address. */
Cons32DeviceStatus g2_raw_managed(uint32_t slot, uint32_t asset, uint32_t offset, uint32_t width,
                                  uint32_t height, uint32_t stride, uint32_t flags)
{
    Cons32DeviceStatus status = raw_access();
    Cons32G2Asset info;
    uint32_t kind = flags & ~CONS32_G2_WRAP;
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if (slot == 0 || slot > G2_RAW_NAMING_SLOTS || width == 0 || width > 4096u || height == 0 ||
        height > 4096u ||
        (kind != CONS32_G2_INPUT4 && kind != CONS32_G2_INPUT8 && kind != CONS32_G2_MAP8) ||
        !g2_asset_resolve(asset, &info)) {
        return CONS32_DEVICE_INVALID;
    }
    uint32_t row = kind == CONS32_G2_INPUT4 ? (width + 1u) / 2u : width;
    if (stride < row || offset > info.bytes || row > info.bytes - offset ||
        height - 1u > (info.bytes - offset - row) / stride) {
        return CONS32_DEVICE_INVALID;
    }
    if (info.lost) {
        return CONS32_DEVICE_LOST;
    }
    uint32_t words[16] = {0};
    words[0] = info.vram + offset;
    words[1] = height << 16 | width;
    words[2] = stride;
    words[3] = 0x80000000u | CONS32_G2_MANAGED | flags;
    return g2_driver_slot(slot, words);
}

/* Only the free slots: partial surface writes would bypass upload lock tracking.
 * Check the whole batch before the first write, then guard short groups as in raw_words. */
Cons32DeviceStatus g2_raw_patch(const Cons32G2Patch *patches, uint32_t count)
{
    Cons32DeviceStatus status = raw_access();
    if (status != CONS32_DEVICE_OK || count == 0) {
        return status;
    }
    if (count > 256u || !g2_word_buffer(patches, count * sizeof(*patches))) {
        return CONS32_DEVICE_INVALID;
    }
    const Cons32G2Patch *end = patches + count;
    for (const Cons32G2Patch *p = patches; p != end; p++) {
        /* Unsigned subtraction also rejects slots below the free range. */
        if (p->slot - FIRST_FREE_SLOT > LAST_SLOT - FIRST_FREE_SLOT ||
            p->word >= CONS32_GFX2_SLOT_WORDS) {
            return CONS32_DEVICE_INVALID;
        }
    }
    return g2_driver_patch(patches, count);
}

Cons32DeviceStatus g2_raw_commit(uint32_t flags, uint32_t *fence)
{
    Cons32DeviceStatus status = raw_access();
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if ((flags & ~(CONS32_G2_RAW_REPEAT | FLIPS)) != 0 || !g2_word_buffer(fence, 4u)) {
        return CONS32_DEVICE_INVALID;
    }
    return g2_driver_commit(flags, fence);
}

/* Each word may be NULL. */
Cons32DeviceStatus g2_raw_result(uint32_t *code, uint32_t *index, uint32_t *cost)
{
    Cons32DeviceStatus status = raw_access();

    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    if ((code != NULL && !g2_word_buffer(code, 4u)) ||
        (index != NULL && !g2_word_buffer(index, 4u)) ||
        (cost != NULL && !g2_word_buffer(cost, 4u))) {
        return CONS32_DEVICE_INVALID;
    }
    uint32_t result = *CONS32_GFX2_COMMIT_RESULT;
    if (code != NULL) {
        *code = result & RESULT_CODE_MASK;
    }
    if (index != NULL) {
        *index = (result >> RESULT_INDEX_SHIFT) & RESULT_INDEX_MASK;
    }
    if (cost != NULL) {
        *cost = *CONS32_GFX2_COMMIT_COST;
    }
    return CONS32_DEVICE_OK;
}

/* STOP is written with ONCE, which marks the screen as the session's (guard.c). With interrupts
 * off a frame that still runs is BUSY, and nothing is written. */
static Cons32DeviceStatus stop_span(bool sleeps)
{
    Cons32DeviceStatus status;
    uint32_t enabled = g2_guard_begin(&status);

    if (status == CONS32_DEVICE_OK && !sleeps &&
        CONS32_GFX2_FRAME_STATE(*CONS32_GFX2_STATUS) != CONS32_GFX2_FRAME_IDLE) {
        status = CONS32_DEVICE_BUSY;
    }
    if (status == CONS32_DEVICE_OK) {
        *CONS32_GFX2_CONTROL = CONS32_GFX2_STOP | CONS32_GFX2_ONCE;
        g2_state.free_running = false;
    }
    g2_guard_end(enabled);
    return status;
}

/* The last commit is waited to its start first, so a pending one is not stranded behind STOP.
 * A frame is published at most G2_SETTLE_FRAMES blanks after it started. */
Cons32DeviceStatus g2_raw_stop(void)
{
    bool sleeps = g2_interrupts_enabled();
    Cons32DeviceStatus status = raw_access();

    if (status == CONS32_DEVICE_OK) {
        status = g2_slot_wait(true);
    }
    if (status == CONS32_DEVICE_OK) {
        status = stop_span(sleeps);
    }
    for (uint32_t blanks = 0; status == CONS32_DEVICE_OK; blanks++) {
        if (CONS32_GFX2_FRAME_STATE(*CONS32_GFX2_STATUS) == CONS32_GFX2_FRAME_IDLE) {
            return CONS32_DEVICE_OK;
        }
        if (blanks == G2_SETTLE_FRAMES) {
            return CONS32_DEVICE_CONFLICT;
        }
        gfx_wait(CONS32_GFX_WAIT_FRAME);
        status = g2_access();
    }
    return status;
}

/* The working set of the bind frame, with the surface slots the owner part and the scene would
 * use withdrawn, since slots 1 to 31 lock uploads; then the bind frame is committed and waited
 * to its publication, as at the open. Raw mode ends with the span that writes the set. */
Cons32DeviceStatus g2_raw_end(void)
{
    Cons32DeviceStatus status = raw_access();
    uint32_t stamp;

    if (status == CONS32_DEVICE_OK && !g2_interrupts_enabled()) {
        status = CONS32_DEVICE_BUSY;
    }
    if (status == CONS32_DEVICE_OK) {
        status = g2_raw_stop();
    }
    if (status != CONS32_DEVICE_OK) {
        return status;
    }
    uint32_t enabled = g2_guard_begin(&status);
    if (status == CONS32_DEVICE_OK) {
        g2_bind_frame();
        for (uint32_t slot = GFX2_SLOT_SCENE_SURFACES; slot < GFX2_SLOT_SPRITES; slot++) {
            CONS32_GFX2_SLOT(slot)[3] = 0;
        }
        g2_state.raw = false;
    }
    g2_guard_end(enabled);
    if (status == CONS32_DEVICE_OK) {
        status = g2_commit(GFX2_PART_OWNER, 0, &stamp);
    }
    return status == CONS32_DEVICE_OK ? g2_wait_published(stamp) : status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
