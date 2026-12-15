/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_internal.h"

/* In the reference profile an accepted COMMIT on edge E opens the copy window, edges E + 1 to E + BANK_COPY_EDGES. Its
 * bus transaction sets the state VALIDATING with a distance of 0, which only the tick of E can
 * see: that tick sets the distance to BANK_COPY_EDGES (format v19, word 16), and each later
 * tick takes one, so it reaches 0 in the tick of E + BANK_COPY_EDGES. No word leaves its range
 * between the transaction and the tick. */
uint64_t gfx2_commit_write(uint8_t *state, uint32_t value)
{
    if (value != 1) {
        return BUS_REFUSAL(VALUE);
    }
    if (gfx2_slot_frozen(state)) {
        return BUS_REFUSAL(BUSY);
    }
    gfx2_word_write(state, GFX2_COMMIT_SEQ, gfx2_word(state, GFX2_COMMIT_SEQ) + 1);
    gfx2_word_write(state, GFX2_COMMIT_STATE, GFX2_COMMIT_VALIDATING);
    gfx2_word_write(state, GFX2_COPY_WINDOW, 0);
    gfx2_word_write(state, GFX2_RELEASE_IN_WINDOW, 0);
    return CONS32_BUS_READY;
}

/* Inside the window a working-bank access takes two wait edges, COMMIT is refused Busy and
 * (stage 2) an upload OPEN is refused with result 2. The window is open from the tick of the
 * COMMIT's edge on; a later bus transaction always sees a nonzero distance. */
bool gfx2_copy_window_open(const uint8_t *state)
{
    return gfx2_word(state, GFX2_COPY_WINDOW) != 0;
}

/* The end of the window publishes the validation result, unless GRAPHICS_RELEASE was written
 * during the window: then the commit is discarded without a result. */
static void window_end(uint8_t *state)
{
    if (gfx2_word(state, GFX2_RELEASE_IN_WINDOW) != 0) {
        gfx2_word_write(state, GFX2_RELEASE_IN_WINDOW, 0);
        gfx2_word_write(state, GFX2_COMMIT_STATE, GFX2_COMMIT_NONE);
        return;
    }
    uint32_t cost = 0;
    uint32_t index = 0;
    const uint8_t *set = gfx2_set_const(state, GFX2_PENDING);
    uint32_t code = graphics_is_compact(state) ? gfx2_metadata(set, state)
                                               : gfx2_validate(set, state, &cost, &index);
    if (code == GFX2_VALID) {
        gfx2_word_write(state, GFX2_COMMIT_STATE, GFX2_COMMIT_PENDING);
        gfx2_word_write(state, GFX2_COMMIT_RESULT, 0);
        gfx2_word_write(state, GFX2_COMMIT_COST, cost);
        return;
    }
    gfx2_word_write(state, GFX2_COMMIT_STATE, GFX2_COMMIT_REFUSED);
    gfx2_word_write(state, GFX2_COMMIT_RESULT, code | index << 16);
    gfx2_word_write(state, GFX2_COMMIT_REFUSALS, gfx2_word(state, GFX2_COMMIT_REFUSALS) + 1);
}

/* Per-edge step 3, the commit window end. */
void gfx2_commit_tick(uint8_t *state)
{
    bool compact = graphics_is_compact(state);
    uint32_t copying = gfx2_word(state, GFX2_COPY_BACKGROUND);
    if (compact && copying) {
        gfx2_word_write(state, GFX2_COPY_BACKGROUND, copying - 1);
    }
    if (gfx2_word(state, GFX2_COMMIT_STATE) != GFX2_COMMIT_VALIDATING) {
        return;
    }
    if (compact) {
        /* One walker. A second submission can freeze edits during execution,
         * but its metadata walk waits for both the walker and slot store. */
        if (copying || gfx2_word(state, GFX2_FRAME_STATE) == GFX2_FRAME_RUNNING) {
            return;
        }
        uint32_t delay = gfx2_word(state, GFX2_CHECK_DELAY);
        if (!delay) {
            /* Estimate four graphics clocks per word plus the surface check. */
            delay = 32 * (GFX2_SLOT_WORDS + 1);
        }
        gfx2_word_write(state, GFX2_CHECK_DELAY, delay - 1);
        if (delay == 1) {
            window_end(state);
        }
        return;
    }
    uint32_t remaining = gfx2_word(state, GFX2_COPY_WINDOW);
    if (remaining == 0) {
        gfx2_word_write(state, GFX2_COPY_WINDOW, GFX2_BANK_COPY_EDGES);
        return;
    }
    gfx2_word_write(state, GFX2_COPY_WINDOW, remaining - 1);
    if (remaining == 1) {
        window_end(state);
    }
}

/* GRAPHICS_RELEASE discards a PENDING or REFUSED commit at once, and marks a commit in its copy
 * window to be discarded when the window ends. COMMIT_RESULT is never touched. */
void gfx2_commit_release(uint8_t *state)
{
    if (graphics_is_compact(state)) {
        gfx2_word_write(state, GFX2_DEFERRED, 0);
        gfx2_word_write(state, GFX2_CHECK_DELAY, 0);
        gfx2_word_write(state, GFX2_COMMIT_STATE, GFX2_COMMIT_NONE);
        return;
    }
    if (gfx2_copy_window_open(state)) {
        gfx2_word_write(state, GFX2_RELEASE_IN_WINDOW, 1);
        return;
    }
    uint32_t commit = gfx2_word(state, GFX2_COMMIT_STATE);
    if (commit == GFX2_COMMIT_PENDING || commit == GFX2_COMMIT_REFUSED) {
        gfx2_word_write(state, GFX2_COMMIT_STATE, GFX2_COMMIT_NONE);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
