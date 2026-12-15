/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "v2_hold.h"

#include <cons32_gfx2.h>

/* The transfer slot of the batch's n-th command: the owner's own range first. */
static uint32_t transfer_slot(uint32_t n)
{
    return n < GFX2_OWNER_SLOTS ? GFX2_SLOT_OWNER_TRANSFERS + n
                                : GFX2_SLOT_SPRITES + (n - GFX2_OWNER_SLOTS);
}

static void copy_view(uint32_t id, const Gfx2SurfaceKey *key)
{
    uint32_t words[CONS32_GFX2_SLOT_WORDS] = {key->base, key->size, key->stride, key->word3};
    gfx2_slot_write(GFX2_SLOT_SCENE_SURFACES + id, words);
}

uint32_t gfx2_write_transfer(uint32_t index, uint32_t at, const Gfx2Transfer *t,
                             Gfx2Copies *copies, const Gfx2SurfaceKey *keys)
{
    uint32_t words[CONS32_GFX2_SLOT_WORDS] = {t->source, t->destination, t->src_xy, t->dst_xy, 0,
                                              0, t->size, t->color, t->mode, t->end_xy};
    uint32_t slot = transfer_slot(index);

    if (slot == GFX2_SLOT_SPRITES) {
        /* The previous owner part has started. Retire its gate before marking this batch
         * wide, so disarming the old part cannot clear the new reservation. */
        uint32_t enabled = gfx_irq_save();
        gfx2_gate_disarm(GFX2_PART_OWNER);
        CONS32_GFX2_SLOT(GFX2_SLOT_GATES)[GFX2_OWNER_WIDE] = 1;
        gfx_irq_restore(enabled);
    }
    uint32_t list[GFX2_COPY_WORDS];
    uint32_t count = 1;
    if (copies && gfx2_copy_program(copies, keys, gfx_state.width, t, slot, words, list)) {
        for (uint32_t i = copies->used - 2; i < copies->used; i++) {
            copy_view(i, &copies->views[i]);
        }
        count = GFX2_COPY_WORDS;
    } else {
        list[0] = (t->op << 24) | slot;
    }
    gfx2_slot_write(slot, words);
    if (slot >= GFX2_SLOT_PROGRAMS && slot <= GFX2_SLOT_UNIFORMS) {
        gfx2_state.programs_stale = true;
    } else if (slot == GFX2_SLOT_SPRITES) {
        gfx2_state.sprites_stale = true;
    }
    for (uint32_t i = 0; i < count; i++) {
        CONS32_GFX2_LIST[GFX2_OWNER_FIRST + at + i] = list[i];
    }
    return count;
}

/* Replay uses the same slot layout as recording. Never mark an unfinished batch armed. */
void gfx2_write_batch(const Gfx2SurfaceKey *keys, uint32_t surfaces, const Gfx2Transfer *commands,
                      uint32_t count)
{
    for (uint32_t i = 0; i < surfaces; i++) {
        const Gfx2SurfaceKey *key = &keys[i];
        uint32_t words[CONS32_GFX2_SLOT_WORDS] = {key->base, key->size, key->stride, key->word3};
        uint32_t enabled = gfx_irq_save();
        if (gfx2_epoch_current()) {
            gfx2_slot_write(GFX2_SLOT_OWNER_SURFACES + i, words);
        }
        gfx_irq_restore(enabled);
    }
    for (uint32_t i = 0; i < count; i++) {
        uint32_t enabled = gfx_irq_save();
        if (gfx2_epoch_current()) {
            gfx2_write_transfer(i, i, &commands[i], NULL, NULL);
        }
        gfx_irq_restore(enabled);
    }
}

/* Wait through publication before restoring later uploads to a reused staging address.
 * The live batch, damage and page synchronization already reflect the original calls. */
Cons32DeviceStatus gfx2_replay_frame(const Gfx2SurfaceKey *keys, uint32_t surfaces,
                                     const Gfx2Transfer *commands, uint32_t count, bool flip)
{
    uint32_t stamp;
    gfx2_write_batch(keys, surfaces, commands, count);
    uint32_t enabled = gfx_irq_save();
    if (!gfx2_epoch_current()) {
        gfx_irq_restore(enabled);
        return CONS32_DEVICE_CONFLICT;
    }
    CONS32_GFX2_LIST[GFX2_OWNER_FIRST + count] = GFX2_JUMP(GFX2_SCENE_GATE);
    gfx_irq_restore(enabled);
    Cons32DeviceStatus status = gfx2_commit(GFX2_PART_OWNER, flip, &stamp);
    if (status == CONS32_DEVICE_OK) {
        status = gfx2_wait(stamp, CONS32_GFX_FRAME_PUBLISHED, 0xffffffffu);
    }
    enabled = gfx_irq_save();
    if (status == CONS32_DEVICE_OK && gfx2_epoch_current()) {
        gfx2_gate_disarm(GFX2_PART_OWNER);
        for (uint32_t i = 0; i < surfaces; i++) {
            CONS32_GFX2_SLOT(GFX2_SLOT_OWNER_SURFACES + i)[3] = 0;
        }
    }
    gfx_irq_restore(enabled);
    return status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
