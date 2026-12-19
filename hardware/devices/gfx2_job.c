// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gfx2_cp.h"

/* A single lease covers the working list, result and download. The active
 * presentation stays live. Release cancels the lease even on owner handoff. */
void gfx2_job_abort(uint8_t *state)
{
    for (uint32_t i = GFX2_JOB_ERROR; i < GFX2_DOWNLOAD_FIFO + 16; i++) {
        gfx2_word_write(state, i, 0);
    }
    gfx2_word_write(state, GFX2_JOB, 0);
}

static uint64_t submit(uint8_t *state)
{
    if (gfx2_slot_frozen(state) || gfx2_upload_unfinished(state) ||
        gfx2_word(state, GFX2_FRAME_STATE) == GFX2_FRAME_RUNNING ||
        gfx2_word(state, GFX2_READY)) {
        return BUS_REFUSAL(BUSY);
    }
    const uint8_t *set = gfx2_set_const(state, GFX2_WORKING);
    Gfx2Cp cp;
    gfx2_cp_reset(&cp, set);
    cp.memory = state;
    gfx2_context(&cp, true);
    uint32_t token = gfx2_word(state, GFX2_JOB_GENERATION) + 1;
    gfx2_word_write(state, GFX2_JOB_GENERATION, token ? token : 1);
    gfx2_word_write(state, GFX2_JOB, GFX2_JOB_RUNNING);
    return CONS32_BUS_READY;
}

/* Jobs use only state, control, numerical draws and barriers. Keep the last
 * completed result in the frozen descriptor bank until explicit release. */
static uint32_t issue(Gfx2Cp *cp)
{
    if (!cp->index) {
        uint32_t code = gfx2_metadata(cp->set, cp->memory);
        if (code) {
            return code;
        }
        if (gfx2_slot_word(cp->set, 0, 5) != GFX2_RASTER_VALID ||
            gfx2_slot_word(cp->set, 0, 0) != gfx2_word(cp->memory, GFX2_RASTER_PAGE0) ||
            gfx2_slot_word(cp->set, 0, 1) != gfx2_word(cp->memory, GFX2_RASTER_PAGE1)) {
            return GFX2_TRANSFER;
        }
    }
    uint32_t header = gfx2_list_word(cp->set, cp->index);
    uint32_t op = GFX2_OPCODE(header);
    if (op == GFX2_OP_VPAL || op == GFX2_OP_DRAWD || (op >= GFX2_OP_LOAD && op != GFX2_OP_FENCE)) {
        return GFX2_STATE;
    }
    uint32_t code = gfx2_walk_step(cp, cp->memory);
    if (code) {
        return code;
    }
    if (op == GFX2_OP_BANDS && !cp->band.format) {
        return GFX2_STATE;
    }
    if (op == GFX2_OP_ENDB && !cp->band.open) {
        gfx2_word_write(cp->memory, GFX2_JOB_RESULT, cp->band.target);
    }
    return cp->ended && !gfx2_word(cp->memory, GFX2_JOB_RESULT) ? GFX2_STATE : GFX2_VALID;
}

static void produce(uint8_t *state)
{
    uint32_t left = gfx2_word(state, GFX2_DOWNLOAD_LEFT);
    uint32_t level = gfx2_word(state, GFX2_DOWNLOAD_LEVEL);
    if (!left || level == 16) {
        return;
    }
    Gfx2Surface s;
    if (!gfx2_surface_read(gfx2_set_const(state, GFX2_WORKING),
                           gfx2_word(state, GFX2_JOB_RESULT), &s)) {
        gfx2_job_abort(state);
        return;
    }
    const uint8_t *input = state + gfx2_offset_vram(state) + s.base;
    uint32_t pos = gfx2_word(state, GFX2_DOWNLOAD_POS);
    uint32_t data = 0;
    for (uint32_t i = 0; i < 4 && left; i++) {
        uint32_t offset = (pos / s.width) * s.stride + pos % s.width;
        data |= (uint32_t)input[offset] << (i * 8);
        pos++;
        left--;
    }
    uint32_t tail = (gfx2_word(state, GFX2_DOWNLOAD_HEAD) + level) & 15u;
    gfx2_word_write(state, GFX2_DOWNLOAD_FIFO + tail, data);
    gfx2_word_write(state, GFX2_DOWNLOAD_LEVEL, level + 1);
    gfx2_word_write(state, GFX2_DOWNLOAD_POS, pos);
    gfx2_word_write(state, GFX2_DOWNLOAD_LEFT, left);
}

void gfx2_job_tick(uint8_t *state)
{
    if (gfx2_word(state, GFX2_JOB) != GFX2_JOB_RUNNING) {
        produce(state);
        return;
    }
    uint32_t wait = gfx2_word(state, GFX2_JOB_DELAY);
    if (wait) {
        gfx2_word_write(state, GFX2_JOB_DELAY, wait - 1);
        return;
    }
    Gfx2Cp cp;
    gfx2_cp_reset(&cp, gfx2_set_const(state, GFX2_WORKING));
    cp.memory = state;
    cp.fill_limit = UINT32_MAX;
    gfx2_context(&cp, false);
    if (cp.ended) {
        gfx2_word_write(state, GFX2_JOB, GFX2_JOB_COMPLETE);
        return;
    }
    uint32_t fills = gfx2_word(state, GFX2_CACHE_FILLS);
    uint32_t code = issue(&cp);
    if (code) {
        gfx2_word_write(state, GFX2_JOB_RESULT, 0);
        gfx2_word_write(state, GFX2_JOB_ERROR, code | cp.index << 16);
        gfx2_word_write(state, GFX2_JOB, GFX2_JOB_FAILED);
        return;
    }
    cp.index = cp.next;
    gfx2_context(&cp, true);
    fills = gfx2_word(state, GFX2_CACHE_FILLS) - fills;
    uint64_t delay = cp.cost + (uint64_t)fills * GFX2_CACHE_COST;
    gfx2_word_write(state, GFX2_JOB_DELAY, delay > UINT32_MAX ? UINT32_MAX : (uint32_t)delay);
}

static uint64_t download(uint8_t *state, uint32_t token)
{
    if (gfx2_word(state, GFX2_JOB) != GFX2_JOB_COMPLETE ||
        gfx2_word(state, GFX2_DOWNLOAD_READ)) {
        return BUS_REFUSAL(BUSY);
    }
    Gfx2Surface s;
    uint32_t first = gfx2_word(state, GFX2_DOWNLOAD_START);
    uint32_t count = gfx2_word(state, GFX2_DOWNLOAD_LENGTH);
    if (!token || token != gfx2_word(state, GFX2_JOB_GENERATION) || !count ||
        !gfx2_surface_read(gfx2_set_const(state, GFX2_WORKING),
                           gfx2_word(state, GFX2_JOB_RESULT), &s) ||
        (uint64_t)first + count > (uint64_t)s.width * s.height) {
        return BUS_REFUSAL(VALUE);
    }
    gfx2_word_write(state, GFX2_DOWNLOAD_LEFT, count);
    gfx2_word_write(state, GFX2_DOWNLOAD_READ, count);
    gfx2_word_write(state, GFX2_DOWNLOAD_POS, first);
    return CONS32_BUS_READY;
}

static uint64_t pop(uint8_t *state)
{
    uint32_t count = gfx2_word(state, GFX2_DOWNLOAD_LEVEL);
    if (!count) {
        return BUS_REFUSAL(BUSY);
    }
    uint32_t head = gfx2_word(state, GFX2_DOWNLOAD_HEAD);
    uint32_t left = gfx2_word(state, GFX2_DOWNLOAD_READ);
    gfx2_word_write(state, GFX2_DOWNLOAD_READ, left > 4 ? left - 4 : 0);
    gfx2_word_write(state, GFX2_DOWNLOAD_LEVEL, count - 1);
    gfx2_word_write(state, GFX2_DOWNLOAD_HEAD, (head + 1) & 15u);
    return CONS32_BUS_READY | gfx2_word(state, GFX2_DOWNLOAD_FIFO + head);
}

uint64_t gfx2_compute_io(uint8_t *state, uint32_t offset, bool write, uint32_t value)
{
    if (write) {
        switch (offset) {
        case 0x374:
            if (value == 1) {
                return submit(state);
            }
            if (value) {
                return BUS_REFUSAL(VALUE);
            }
            gfx2_job_abort(state);
            break;
        case 0x37c:
        case 0x380:
            gfx2_word_write(state, offset == 0x37c ? GFX2_DOWNLOAD_START : GFX2_DOWNLOAD_LENGTH, value);
            break;
        case 0x384:
            return download(state, value);
        default:
            return BUS_REFUSAL(DIRECTION);
        }
        return CONS32_BUS_READY;
    }
    if (offset == 0x38c) {
        return pop(state);
    }
    return CONS32_BUS_READY | gfx2_job_read(state, offset);
}

uint32_t gfx2_job_read(const uint8_t *state, uint32_t offset)
{
    switch (offset) {
    case 0x370:
        return 63u; /* Bit 5: the true-colour raster (ADR 0071). */
    case 0x374:
        return gfx2_word(state, GFX2_JOB);
    case 0x378:
        return gfx2_word(state, GFX2_JOB_GENERATION);
    case 0x37c:
        return gfx2_word(state, GFX2_JOB_ERROR);
    case 0x380:
        return gfx2_word(state, GFX2_DOWNLOAD_READ);
    case 0x384:
        return gfx2_word(state, GFX2_DOWNLOAD_LEFT);
    case 0x388:
        return gfx2_word(state, GFX2_DOWNLOAD_LEVEL);
    default:
        return 0;
    }
}
