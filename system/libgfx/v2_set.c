/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"

#include <cons32_gfx2.h>
#include <string.h>

/* The working set's layout (spec/abi/libgfx-v3-frames.md#the-working-set): the two gates, the
 * gate record in slot 255 and the frame descriptor in slot 0. The owner and a scene lessee are
 * different tasks, so what they share is kept in the banks and read back from them. */

Gfx2State gfx2_state;

static uint32_t gate_index(uint32_t part)
{
    return part == GFX2_PART_SCENE ? GFX2_SCENE_GATE : GFX2_OWNER_GATE;
}

/* A disarmed gate jumps past its part: to the scene gate, or to END. */
static uint32_t gate_skip(uint32_t part)
{
    return part == GFX2_PART_SCENE ? GFX2_JUMP(GFX2_LIST_END) : GFX2_JUMP(GFX2_SCENE_GATE);
}

static uint32_t flip_bit(uint32_t part)
{
    return part == GFX2_PART_SCENE ? GFX2_FRAME_FLIP_SCENE : GFX2_FRAME_FLIP_RASTER;
}

/* The gate record: words 0 and 1 the owner part's armed word and stamp, 2 and 3 the scene's. */
static volatile uint32_t *gate_record(uint32_t part)
{
    return CONS32_GFX2_SLOT(GFX2_SLOT_GATES) + 2u * part;
}

bool gfx2_gate_armed(uint32_t part, uint32_t *stamp)
{
    const volatile uint32_t *record = gate_record(part);

    *stamp = record[1];
    return record[0] != 0;
}

void gfx2_gate_arm(uint32_t part, uint32_t stamp)
{
    volatile uint32_t *record = gate_record(part);

    if (part == GFX2_PART_SCENE) {
        CONS32_GFX2_SLOT(GFX2_SLOT_GATES)[GFX2_SCENE_AUTHOR] = gfx_state.scene ? gfx_state.owner : 0;
    }
    record[1] = stamp;
    record[0] = 1;
    CONS32_GFX2_LIST[gate_index(part)] = GFX2_FENCE;
}

/* The part is skipped and its flip is withdrawn, so a later frame leaves its pair alone. */
void gfx2_gate_disarm(uint32_t part)
{
    volatile uint32_t *frame = CONS32_GFX2_SLOT(GFX2_SLOT_FRAME);

    /* A valid scene pair latches its size even without a flip. Cancelling an unstarted
     * scene must also undo its resize, or the next raster frame crops the old front. */
    if (part == GFX2_PART_SCENE && (frame[GFX2_FRAME_FLAGS] & GFX2_FRAME_FLIP_SCENE) != 0 &&
        !GFX2_REACHED(*CONS32_GFX2_FRAME_COMMIT, gate_record(part)[1])) {
        frame[GFX2_FRAME_SCENE_SIZE] = CONS32_GFX2_SLOT(GFX2_SLOT_GATES)[GFX2_PREVIOUS_SIZE];
    }
    CONS32_GFX2_LIST[gate_index(part)] = gate_skip(part);
    frame[GFX2_FRAME_FLAGS] &= ~flip_bit(part);
    gate_record(part)[0] = 0;
    if (part == GFX2_PART_SCENE) {
        CONS32_GFX2_SLOT(GFX2_SLOT_GATES)[GFX2_SCENE_AUTHOR] = 0;
    } else {
        CONS32_GFX2_SLOT(GFX2_SLOT_GATES)[GFX2_OWNER_WIDE] = 0;
    }
}

/* The part's frame flips its pair at publication. A scene's frame also carries its size. */
void gfx2_gate_flip(uint32_t part)
{
    volatile uint32_t *frame = CONS32_GFX2_SLOT(GFX2_SLOT_FRAME);

    if (part == GFX2_PART_SCENE) {
        if ((frame[GFX2_FRAME_FLAGS] & GFX2_FRAME_FLIP_SCENE) == 0) {
            CONS32_GFX2_SLOT(GFX2_SLOT_GATES)[GFX2_PREVIOUS_SIZE] = frame[GFX2_FRAME_SCENE_SIZE];
        }
        frame[GFX2_FRAME_SCENE_SIZE] = gfx2_state.scene_size;
    }
    frame[GFX2_FRAME_FLAGS] |= flip_bit(part) |
                              (part == GFX2_PART_SCENE ? GFX2_FRAME_SCENE_VALID : 0u);
}

/* Word 3 is cleared first and written last. It holds a surface's VALID bit, so at every instant
 * another session might commit, the slot is complete or is not a valid surface. */
void gfx2_slot_write(uint32_t slot, const uint32_t *words)
{
    volatile uint32_t *target = CONS32_GFX2_SLOT(slot);

    /* The VxD translates the complete source and writes one slot
     * with IRQs masked. No other program can commit partway through. */
    if (program_limit() == 0xF0000000u && slot >= GFX2_SLOT_SPRITES &&
        slot < GFX2_SLOT_GATES && gfx2_upload_direct((const uint8_t *)words, 64)) {
        __builtin_movew(target, words, CONS32_GFX2_SLOT_WORDS);
        return;
    }
    target[3] = 0;
    if (program_limit() == 0xF0000000u && gfx2_upload_direct((const uint8_t *)words, 64)) {
        /* Keep the valid bit clear throughout both bounded moves. */
        __builtin_movew(target, words, 3);
        __builtin_movew(target + 4, words + 4, CONS32_GFX2_SLOT_WORDS - 4u);
        target[3] = words[3];
        return;
    }
    for (uint32_t i = 0; i < CONS32_GFX2_SLOT_WORDS; i++) {
        if (i != 3u) {
            target[i] = words[i];
        }
    }
    target[3] = words[3];
}

void gfx2_set_init(uint32_t valid_pairs)
{
    uint32_t frame[CONS32_GFX2_SLOT_WORDS] = {GFX2_RASTER_1024_0, GFX2_RASTER_1024_1, GFX2_SCENE_0,
                                              GFX2_SCENE_1, GFX2_SCENE_SIZE_RESET, valid_pairs};
    uint32_t record[CONS32_GFX2_SLOT_WORDS] = {0};
    volatile uint32_t *list = CONS32_GFX2_LIST;
    uint32_t enabled = gfx_irq_save();

    list[GFX2_OWNER_GATE] = gate_skip(GFX2_PART_OWNER);
    list[GFX2_SCENE_GATE] = gate_skip(GFX2_PART_SCENE);
    list[GFX2_OWNER_FIRST] = GFX2_JUMP(GFX2_SCENE_GATE);
    list[GFX2_SCENE_FIRST] = GFX2_JUMP(GFX2_LIST_END);
    list[GFX2_LIST_END] = 0;
    gfx2_slot_write(GFX2_SLOT_FRAME, frame);
    gfx2_slot_write(GFX2_SLOT_GATES, record);

    gfx2_fences_init();
    gfx_irq_restore(enabled);
}

/* The caller holds interrupts off. A lessee takes a private starting point without modifying
 * the shared frame descriptor, lists or gate record. */
void gfx2_fences_init(void)
{
    memset(&gfx2_state, 0, sizeof(gfx2_state));
    gfx2_state.base = *CONS32_GFX2_COMMIT_SEQ;
    gfx2_state.issued = gfx2_state.base;
    gfx2_state.prior = gfx2_state.base;
    gfx2_state.started = gfx2_state.base;
    gfx2_state.published = gfx2_state.base;
    gfx2_state.commit_seq = gfx2_state.base;
    gfx2_state.oldest = gfx2_state.base;
    gfx2_state.scene_size = GFX2_SCENE_SIZE_RESET;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
