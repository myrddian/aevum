/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "gfx2_profile.h"

#include <stddef.h>

/* A command boundary is a device event. Keep only architectural fields across
 * events, in device words. Never persist the host's pointers, profile or ABI
 * padding. Command charges start at zero for each issue. */
typedef struct {
    uint8_t *state;
    uint32_t word;
    bool saving;
} Cursor;

static uint32_t field(Cursor *cursor, uint32_t value)
{
    uint32_t word = cursor->word++;
    if (cursor->saving) {
        gfx2_word_write(cursor->state, word, value);
        return value;
    }
    return gfx2_word(cursor->state, word);
}

static void fields(Cursor *cursor, uint32_t *values, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        values[i] = field(cursor, values[i]);
    }
}

static void context(Gfx2Cp *cp, bool saving)
{
    Cursor c = {cp->memory, GFX2_CP_CONTEXT, saving};
    cp->index = field(&c, cp->index);
    cp->decoded = field(&c, cp->decoded);
    cp->ended = field(&c, cp->ended);
    cp->front[0] = field(&c, cp->front[0]);
    fields(&c, cp->surface, GFX2_SURFACE_BINDINGS);
    fields(&c, cp->uniform, GFX2_UNIFORMS);
    cp->program.first = field(&c, cp->program.first);
    cp->program.count = field(&c, cp->program.count);
    cp->program.charge = field(&c, cp->program.charge);
    cp->rowtab.slot = field(&c, cp->rowtab.slot);
    cp->rowtab.first = field(&c, cp->rowtab.first);
    cp->rowtab.count = field(&c, cp->rowtab.count);
    cp->rowtab.enabled = field(&c, cp->rowtab.enabled);
    fields(&c, cp->remap, 4);
    cp->band.target = field(&c, cp->band.target);
    cp->band.height = field(&c, cp->band.height);
    cp->band.index = field(&c, cp->band.index);
    cp->band.count = field(&c, cp->band.count);
    cp->band.body = field(&c, cp->band.body);
    cp->band.open = field(&c, cp->band.open);
    cp->loop_depth = field(&c, cp->loop_depth);
    fields(&c, cp->loop_start, GFX2_LOOP_DEPTH);
    fields(&c, cp->loop_count, GFX2_LOOP_DEPTH);
    cp->call_depth = field(&c, cp->call_depth);
    fields(&c, cp->call_return, GFX2_CALL_DEPTH);
    fields(&c, cp->call_loops, GFX2_CALL_DEPTH);
}

_Static_assert(GFX2_CP_CONTEXT + 23 + GFX2_SURFACE_BINDINGS + GFX2_UNIFORMS +
                   2 * (GFX2_LOOP_DEPTH + GFX2_CALL_DEPTH) <= CONS32_V2_GFX_WORDS,
               "compact walker fits the internal register page");

void gfx2_compact_start(uint8_t *state, void *profile)
{
    Gfx2Cp cp;
    gfx2_cp_reset(&cp, gfx2_set_const(state, GFX2_ACTIVE));
    cp.memory = state;
    cp.profile = profile;
    cp.front[0] = gfx2_word(state, GFX2_RASTER_FRONT);
    gfx2_word_write(state, GFX2_EXPORT_SERVICE, 0);
    context(&cp, true);
    gfx2_word_write(state, GFX2_FRAME_REMAINING, 1);
    if (profile != NULL) {
        gfx2_profile_begin(&cp, 0);
    }
}

/* Refuse the running list without rewinding it. Preserve the previous
 * presentation if still waiting. Its ID is independent of FRAME_COMMIT. */
static void fail(uint8_t *state, uint32_t code, uint32_t index)
{
    bool saved = gfx2_word(state, GFX2_READY) != 0;
    gfx2_word_write(state, GFX2_FRAME_STATE, saved ? GFX2_FRAME_COMPLETE : GFX2_FRAME_IDLE);
    gfx2_word_write(state, GFX2_CONTROL, GFX2_CONTROL_STOP);
    gfx2_word_write(state, GFX2_COMMIT_STATE, GFX2_COMMIT_REFUSED);
    gfx2_word_write(state, GFX2_COMMIT_RESULT, code | index << 16);
    gfx2_word_write(state, GFX2_COMMIT_REFUSALS, gfx2_word(state, GFX2_COMMIT_REFUSALS) + 1);
    gfx2_word_write(state, GFX2_LIST_ERROR, 1);
    gfx2_word_write(state, GFX2_ENGINE_FAILED, code == GFX2_ENGINE);
    gfx2_word_write(state, GFX2_HAVE_ACTIVE, 0);
    gfx2_word_write(state, GFX2_CHECK_DELAY, 0);
    gfx2_word_write(state, GFX2_DEFERRED, 0);
    gfx2_word_write(state, GFX2_WAIT_PAGE, 0);
}

/* No-scan service estimates, in 16 MHz CPU ticks. The packed writer sends
 * one 64-bit word and receives one reply in two graphics clocks. Realign on
 * every row. Enabled edge bytes still take one physical write. */
uint32_t gfx2_compact_write_ticks(uint32_t first, uint32_t stride, uint32_t width, uint32_t rows)
{
    if (!width || !rows) {
        return 0;
    }
    uint32_t beats = 0;
    for (uint32_t y = 0; y < rows; y++) {
        beats += (((first + y * stride) & 7) + width + 7) / 8;
    }
    return (beats + 1) / 2;
}

/* An export can overlap the next independent band's work. A managed binding
 * may access VRAM, so charge it conservatively even for an unused binding. */
static bool independent_draw(const Gfx2Cp *cp)
{
    Gfx2Surface surface;
    if (cp->rowtab.enabled && gfx2_surface_read(cp->set, cp->rowtab.slot, &surface) &&
        surface.managed) {
        return false;
    }
    for (uint32_t i = 0; i < GFX2_SURFACE_BINDINGS; i++) {
        if (gfx2_surface_read(cp->set, cp->surface[i], &surface) && surface.managed) {
            return false;
        }
    }
    return true;
}

/* This is an estimate of the scoreboard at command boundaries. Memory effects
 * occur in issue order. The next transfer, barrier or retirement must wait
 * out any remaining export time. A new BANDS can reuse physical bank zero. */
static uint32_t service(Gfx2Cp *cp, uint32_t op, uint32_t fills)
{
    uint8_t *state = cp->memory;
    uint32_t pending = gfx2_word(state, GFX2_EXPORT_SERVICE);
    bool draw = op == GFX2_OP_DRAW || op == GFX2_OP_DRAWD;
    bool wait = op == GFX2_OP_END || op >= GFX2_OP_BANDS ||
                (pending && draw && !independent_draw(cp));
    uint64_t delay = cp->cost + (uint64_t)fills * GFX2_CACHE_COST;
    if (op == GFX2_OP_ENDB) {
        /* gfx2_band_close computes the packed write service before swapping
         * banks. Do not make the next independent draw pay it twice. */
        uint32_t exporting = (uint32_t)cp->cost;
        delay = 1;
        gfx2_word_write(state, GFX2_EXPORT_SERVICE, exporting);
    } else {
        if (op != GFX2_OP_COPY && op != GFX2_OP_FILL) {
            delay += (cp->bytes + GFX2_R_MIN - 1) / GFX2_R_MIN;
        }
        gfx2_word_write(state, GFX2_EXPORT_SERVICE,
                        wait || delay >= pending ? 0 : pending - (uint32_t)delay);
    }
    if (wait) {
        delay += pending;
    }
    if (!delay) {
        return 1;
    }
    return delay > UINT32_MAX ? UINT32_MAX : (uint32_t)delay;
}

/* These host estimates are never returned through the compact cost ports. */
void gfx2_compact_issue(uint8_t *state, void *profile)
{
    Gfx2Cp cp;
    gfx2_cp_reset(&cp, gfx2_set_const(state, GFX2_ACTIVE));
    cp.memory = state;
    cp.profile = profile;
    cp.fill_limit = UINT32_MAX;
    context(&cp, false);
    if (cp.ended) {
        return;
    }
    uint32_t fills = gfx2_word(state, GFX2_CACHE_FILLS);
    uint32_t op = GFX2_OPCODE(gfx2_list_word(cp.set, cp.index));
    uint32_t code = gfx2_walk_step(&cp, state);
    if (code != GFX2_VALID) {
        fail(state, code, cp.index);
        return;
    }
    cp.index = cp.next;
    context(&cp, true);
    uint32_t ticks = service(&cp, op, gfx2_word(state, GFX2_CACHE_FILLS) - fills);
    gfx2_word_write(state, GFX2_FRAME_REMAINING, ticks);
    gfx2_word_write(state, GFX2_FRAME_COST, gfx2_word(state, GFX2_FRAME_COST) + ticks);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
