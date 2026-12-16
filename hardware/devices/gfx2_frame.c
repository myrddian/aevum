/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_internal.h"

#include "video_internal.h"
#include "video_stage.h"

#include <string.h>

/* A single completed presentation can wait independently of the renderer. Backpressure
 * at its input keeps a second result in the renderer until the first is consumed. */
static void finish(uint8_t *state)
{
    if (gfx2_word(state, GFX2_FRAME_STATE) != GFX2_FRAME_RUNNING ||
        gfx2_word(state, GFX2_FRAME_REMAINING) || gfx2_word(state, GFX2_READY)) {
        return;
    }
    memcpy(gfx2_set(state, GFX2_PRESENTATION) + CONS32_V2_LIST_BYTES,
           gfx2_set(state, GFX2_ACTIVE) + CONS32_V2_LIST_BYTES, GFX2_PRESENTATION_BYTES);
    gfx2_word_write(state, GFX2_READY_COMMIT, gfx2_word(state, GFX2_FRAME_COMMIT));
    gfx2_word_write(state, GFX2_READY, 1);
    gfx2_word_write(state, GFX2_FRAME_STATE, GFX2_FRAME_COMPLETE);
}

/* Toggles a pair's front index when its flip bit is set, then latches a valid pair's pages. */
static void publish_pair(uint8_t *state, const uint8_t *set, uint32_t pair)
{
    uint32_t flags = gfx2_slot_word(set, 0, 5);
    if (!(flags & (GFX2_RASTER_VALID << pair))) {
        return;
    }
    uint32_t front = GFX2_RASTER_FRONT + pair;
    if (flags & (GFX2_RASTER_FLIP << pair)) {
        gfx2_word_write(state, front, gfx2_word(state, front) ^ 1);
    }
    for (uint32_t page = 0; page < 2; page++) {
        uint32_t word = 2 * pair + page;
        gfx2_word_write(state, GFX2_RASTER_PAGE0 + word, gfx2_slot_word(set, 0, word));
    }
    if (pair == 1) {
        gfx2_word_write(state, GFX2_SCENE_SIZE, gfx2_slot_word(set, 0, 4));
    }
}

static void publish(uint8_t *state, void *profile)
{
    if (!gfx2_word(state, GFX2_READY)) {
        return;
    }
    uint8_t *ready = gfx2_set(state, GFX2_PRESENTATION);
    if (graphics_is_compact(state) && gfx2_word(state, GFX2_PALETTE_PENDING)) {
        memcpy(state + CONS32_PALETTE_OFFSET, state + GFX2_STAGED_OFFSET, 1024);
        gfx2_word_write(state, GFX2_PALETTE_PENDING, 0);
    }
    publish_pair(state, ready, 0);
    if (!graphics_is_compact(state)) {
        publish_pair(state, ready, 1);
    }
    memset(ready + CONS32_V2_LIST_BYTES, 0, GFX2_PRESENTATION_BYTES);
    gfx2_word_write(state, GFX2_PUBLISHED_COMMIT, gfx2_word(state, GFX2_READY_COMMIT));
    gfx2_word_write(state, GFX2_READY_COMMIT, 0);
    gfx2_word_write(state, GFX2_READY, 0);
    gfx2_word_write(state, GFX2_FRAME_PUBLISHED, gfx2_word(state, GFX2_FRAME_PUBLISHED) + 1);
    irq_raise(state, IRQ_FRAME_PUBLISHED);
    if (gfx2_word(state, GFX2_FRAME_STATE) == GFX2_FRAME_COMPLETE) {
        gfx2_word_write(state, GFX2_FRAME_STATE, GFX2_FRAME_IDLE);
    }
    /* Resolve the successor's back page only after the earlier flip. Its simulated
     * work elapsed from dispatch. A blocked final write can now drain. */
    if (gfx2_word(state, GFX2_WAIT_PAGE)) {
        gfx2_word_write(state, GFX2_WAIT_PAGE, 0);
        if (graphics_is_compact(state)) {
            gfx2_compact_start(state, profile);
            return;
        }
        uint32_t phase = gfx2_word(state, GFX2_START_PHASE);
        gfx2_execute(state, profile,
                     (VIDEO_CLOCK_HZ - phase + VIDEO_REFRESH_HZ - 1) / VIDEO_REFRESH_HZ);
    }
    finish(state);
}

static void frame_start(uint8_t *state, bool blank, void *profile)
{
    uint32_t control = gfx2_word(state, GFX2_CONTROL);
    uint32_t frame = gfx2_word(state, GFX2_FRAME_STATE);
    if (frame == GFX2_FRAME_RUNNING || (control & GFX2_CONTROL_STOP)) {
        return;
    }
    bool compact = graphics_is_compact(state);
    uint32_t commit = gfx2_word(state, GFX2_COMMIT_STATE);
    bool pending = commit == GFX2_COMMIT_PENDING;
    if (compact && !pending &&
        (!gfx2_word(state, GFX2_HAVE_ACTIVE) || commit == GFX2_COMMIT_VALIDATING)) {
        return;
    }
    /* Only implicit replay is paced by the display. */
    if (!pending && (!blank || frame != GFX2_FRAME_IDLE)) {
        return;
    }
    uint8_t *set = gfx2_set(state, pending ? GFX2_PENDING : GFX2_ACTIVE);
    if (gfx2_upload_blocks(state, set)) {
        gfx2_word_write(state, GFX2_DEFERRED, 1);
        return;
    }
    uint32_t cost = 0, index;
    if (!compact && gfx2_validate(set, state, &cost, &index) != GFX2_VALID) {
        return;
    }
    gfx2_word_write(state, GFX2_DEFERRED, 0);
    if (pending) {
        /* Canonical storage by role. The returned slot inherits the submitted bytes
         * so an incremental producer needs only a single shadow. */
        memcpy(gfx2_set(state, GFX2_ACTIVE), set, CONS32_V2_SET_BYTES);
        if (compact) {
            /* Inheritance takes two graphics clocks per word, four per CPU edge.
             * The canonical edit slot already holds the inherited bytes. */
            gfx2_word_write(state, GFX2_COPY_BACKGROUND, CONS32_V2_SET_BYTES / 8);
            gfx2_word_write(state, GFX2_HAVE_ACTIVE, 1);
        }
        gfx2_word_write(state, GFX2_FRAME_COMMIT, gfx2_word(state, GFX2_COMMIT_SEQ));
        gfx2_word_write(state, GFX2_COMMIT_STATE, GFX2_COMMIT_NONE);
    }
    if (compact) {
        gfx2_word_write(state, GFX2_LIST_ERROR, 0);
    }
    gfx2_word_write(state, GFX2_FRAME_STATE, GFX2_FRAME_RUNNING);
    gfx2_word_write(state, GFX2_CACHE_FILLS, 0);
    gfx2_word_write(state, GFX2_FRAME_COST, cost);
    gfx2_word_write(state, GFX2_FRAME_REMAINING, cost);
    gfx2_word_write(state, GFX2_FRAME_STARTED, gfx2_word(state, GFX2_FRAME_STARTED) + 1);
    gfx2_word_write(state, GFX2_START_BLANK, video_read(state, VIDEO_FRAME));
    gfx2_word_write(state, GFX2_START_PHASE, video_read(state, VIDEO_ACCUMULATOR));
    if (gfx2_word(state, GFX2_READY) && gfx2_page_wait(state, set)) {
        gfx2_word_write(state, GFX2_WAIT_PAGE, 1);
    } else if (compact) {
        gfx2_compact_start(state, profile);
    } else {
        gfx2_execute(state, profile, 0);
    }
    irq_raise(state, IRQ_FRAME_START);
    if (control & GFX2_CONTROL_ONCE) {
        gfx2_word_write(state, GFX2_CONTROL, control | GFX2_CONTROL_STOP);
    }
}

VideoListOwner gfx2_tick(uint8_t *state, bool list_enabled, void *profile)
{
    bool compact = graphics_is_compact(state);
    bool checking = gfx2_word(state, GFX2_COMMIT_STATE) == GFX2_COMMIT_VALIDATING;
    bool running = gfx2_word(state, GFX2_FRAME_STATE) == GFX2_FRAME_RUNNING;
    gfx2_upload_drain(state, profile);
    uint32_t remaining = gfx2_word(state, GFX2_FRAME_REMAINING);
    if (remaining) {
        gfx2_word_write(state, GFX2_FRAME_REMAINING, remaining - 1);
    }
    if (compact && running && remaining == 1) {
        gfx2_compact_issue(state, profile);
    }
    if (remaining <= 1) {
        finish(state);
    }
    gfx2_commit_tick(state);

    VideoListOwner published = {0};
    uint32_t accumulator = video_read(state, VIDEO_ACCUMULATOR) + VIDEO_REFRESH_HZ;
    bool blank = accumulator >= VIDEO_CLOCK_HZ;
    video_write(state, VIDEO_ACCUMULATOR, blank ? accumulator - VIDEO_CLOCK_HZ : accumulator);
    if (blank) {
        uint32_t next = video_read(state, VIDEO_FRAME) + 1;
        if (list_enabled && !compact) {
            published = video_stage_latch(state, next);
        }
        if (!compact) {
            video_display_latch(state);
        }
        if (gfx2_word(state, GFX2_READY) || !running) {
            video_copper_latch_display(state);
        }
        publish(state, profile);
        video_write(state, VIDEO_FRAME, next);
    }
    if (compact && gfx2_word(state, GFX2_JOB)) {
        gfx2_job_tick(state);
    } else {
        frame_start(state, blank && !(compact && checking), profile);
    }
    if (blank) {
        irq_raise(state, IRQ_VBLANK);
    }
    return published;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
