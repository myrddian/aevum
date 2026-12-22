/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "copper.h"

GfxCopperDraft gfx_copper_draft;

void gfx_copper_reset(void)
{
    gfx_copper_draft.open = false;
}

static bool move_valid(uint32_t line, uint32_t target, uint32_t value)
{
    if (gfx_copper_draft.domain == AEVUM_GFX_COPPER_SCENE) {
        return line < 480u && target <= AEVUM_COPPER_BG1_REF_Y &&
               (target != AEVUM_COPPER_BACKDROP || value <= 255u);
    }
    if (line >= 768u) {
        return false;
    }
    if (gfx_single_raster()) {
        return target >= AEVUM_COPPER_RASTER_RGB(0) && target <= AEVUM_COPPER_RASTER_RGB(255) &&
               value <= 0xffffffu;
    }
    if (target <= AEVUM_COPPER_PRESENT_KEY) {
        return (target != AEVUM_COPPER_PRESENT_CONTROL || value <= 3u) &&
               (target != AEVUM_COPPER_PRESENT_KEY || value <= 255u);
    }
    /* Peripherals v11: the glyph registers obey their bus value rules, and region words take
     * every value. */
    if (target == AEVUM_COPPER_GLYPH_CONTROL) {
        return value <= 5u;
    }
    if (target == AEVUM_COPPER_GLYPH_FONT) {
        return value <= 0xfffu;
    }
    if (target == AEVUM_COPPER_GLYPH_ORIGIN ||
        (target >= AEVUM_COPPER_REGION(0, 0) && target <= AEVUM_COPPER_REGION(15, 3))) {
        return true;
    }
    return target >= AEVUM_COPPER_RASTER_RGB(0) && target <= AEVUM_COPPER_SCENE_RGB(255) &&
           value <= 0xffffffu;
}

AevumDeviceStatus gfx_copper_begin(uint32_t domain)
{
    if (domain > AEVUM_GFX_COPPER_DISPLAY) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = gfx_copper_begin_idle(domain);
    if (status == AEVUM_DEVICE_OK) {
        gfx_copper_draft.domain = domain;
        gfx_copper_draft.count = 0;
        gfx_copper_draft.line = 0;
        gfx_copper_draft.on_line = 0;
        gfx_copper_draft.open = true;
    }
    return status;
}

AevumDeviceStatus gfx_copper_move(uint32_t line, uint32_t target, uint32_t value)
{
    /* Only the private draft changes here. For an idle display session
     * validate the caller locally. Commit still requires a live claim,
     * epoch and free bank before any device write. */
    AevumDeviceStatus status;
    if (gfx_copper_draft.domain == AEVUM_GFX_COPPER_DISPLAY && gfx_state.opened &&
        !gfx_state.scene && !gfx_state.pane && gfx_state.job.kind == GFX_NONE && !gfx_state.queue_job) {
        status = gfx_access();
    } else {
        status = gfx_copper_idle(gfx_copper_draft.domain);
    }
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (!gfx_copper_draft.open || !move_valid(line, target, value) || line < gfx_copper_draft.line ||
        (line == gfx_copper_draft.line && gfx_copper_draft.on_line == 8u) || gfx_copper_draft.count == 1023u) {
        return AEVUM_DEVICE_INVALID;
    }
    gfx_copper_draft.words[gfx_copper_draft.count * 2u] = AEVUM_COPPER_MOVE(line, target);
    gfx_copper_draft.words[gfx_copper_draft.count * 2u + 1u] = value;
    gfx_copper_draft.count++;
    gfx_copper_draft.on_line = line == gfx_copper_draft.line ? gfx_copper_draft.on_line + 1u : 1u;
    gfx_copper_draft.line = line;
    return AEVUM_DEVICE_OK;
}

volatile uint32_t *gfx_copper_selector(uint32_t domain)
{
    return domain == AEVUM_GFX_COPPER_SCENE ? AEVUM_SCENE_COPPER : AEVUM_DISPLAY_COPPER;
}

AevumDeviceStatus gfx_copper_emit_guard(uint32_t domain)
{
    if (domain == AEVUM_GFX_COPPER_SCENE) {
        return gfx_scene_guard();
    }
    return GFX_CURRENT() ? AEVUM_DEVICE_OK : AEVUM_DEVICE_CONFLICT;
}

uint32_t gfx_copper_choose_bank(uint32_t requested, uint32_t effective)
{
    if ((requested & AEVUM_COPPER_ENABLE) == 0) {
        return (effective & AEVUM_COPPER_ENABLE) ? ((effective >> 1) ^ 1u) : 0u;
    }
    return (requested >> 1) ^ 1u;
}

AevumDeviceStatus gfx_copper_check_bank(uint32_t domain, uint32_t requested, uint32_t next)
{
    AevumDeviceStatus status = gfx_copper_emit_guard(domain);
    if (status == AEVUM_DEVICE_OK && *gfx_copper_selector(domain) != requested) {
        return AEVUM_DEVICE_CONFLICT;
    }
    if (status == AEVUM_DEVICE_OK && domain == AEVUM_GFX_COPPER_DISPLAY &&
        (*AEVUM_DISPLAY_COPPER_STATUS & COPPER_SELECTED) == next) {
        return AEVUM_DEVICE_BUSY;
    }
    return status;
}

static AevumDeviceStatus write_list(uint32_t domain, uint32_t bank, uint32_t requested)
{
    volatile uint32_t *target = AEVUM_DISPLAY_COPPER_BANK(bank);
    if (domain == AEVUM_GFX_COPPER_SCENE) {
        target = AEVUM_SCENE_COPPER_BANK(bank);
    }
    uint32_t next = AEVUM_COPPER_ENABLE | (bank << 1);
    uint32_t count = 2u * (gfx_copper_draft.count + 1u);
    for (uint32_t offset = 0; offset < count; offset += GFX_BATCH) {
        uint32_t end = offset + GFX_BATCH;
        if (end > count) {
            end = count;
        }
        uint32_t enabled = gfx_irq_save();
        AevumDeviceStatus status = gfx_copper_check_bank(domain, requested, next);
        if (status == AEVUM_DEVICE_OK && enabled == 2u && domain == AEVUM_GFX_COPPER_DISPLAY) {
            if (__builtin_movew(target + offset, gfx_copper_draft.words + offset, end - offset)) {
                status = AEVUM_DEVICE_REFUSED;
            }
        } else if (status == AEVUM_DEVICE_OK) {
            for (uint32_t i = offset; i < end; i++) {
                target[i] = gfx_copper_draft.words[i];
            }
        }
        gfx_irq_restore(enabled);
        if (status != AEVUM_DEVICE_OK) {
            return status;
        }
    }
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus gfx_copper_poll_display(uint32_t selection, uint32_t before,
                                            uint32_t *result)
{
    uint32_t enabled = gfx_irq_save();
    uint32_t frame = *AEVUM_VIDEO_FRAME;
    uint32_t effective = *AEVUM_DISPLAY_COPPER_STATUS;
    bool deferred = effective != selection && GFX_V2() && gfx2_display_deferred();
    bool stable = *AEVUM_VIDEO_FRAME == frame;
    bool requested = GFX_CURRENT() && *AEVUM_DISPLAY_COPPER == selection;
    gfx_irq_restore(enabled);
    if (!requested) {
        return AEVUM_DEVICE_CONFLICT;
    }
    if (!stable || frame == before || deferred) {
        return AEVUM_DEVICE_PENDING;
    }
    if (effective != selection) {
        return AEVUM_DEVICE_CONFLICT;
    }
    if (result) {
        *result = frame;
    }
    return AEVUM_DEVICE_OK;
}

static AevumDeviceStatus wait_display(uint32_t selection, uint32_t before, uint32_t *result)
{
    AevumDeviceStatus status;
    do {
        status = gfx_copper_poll_display(selection, before, result);
        if (status == AEVUM_DEVICE_PENDING && __builtin_rdctx(7) != 0 &&
            *AEVUM_VIDEO_FRAME == before) {
            gfx_wait(AEVUM_GFX_WAIT_FRAME);
        }
    } while (status == AEVUM_DEVICE_PENDING);
    return status;
}

static AevumDeviceStatus select_copper(uint32_t domain, uint32_t selection, uint32_t *result)
{
    uint32_t enabled = gfx_irq_save();
    AevumDeviceStatus status = gfx_copper_emit_guard(domain);
    uint32_t frame = *AEVUM_VIDEO_FRAME;
    if (status == AEVUM_DEVICE_OK) {
        *gfx_copper_selector(domain) = selection;
        /* Sample after the store. If a blank intervened, recheck on the next blank. */
        if (*AEVUM_VIDEO_FRAME != frame) {
            frame = *AEVUM_VIDEO_FRAME;
        }
    }
    gfx_irq_restore(enabled);
    if (status == AEVUM_DEVICE_OK && domain == AEVUM_GFX_COPPER_DISPLAY) {
        return wait_display(selection, frame, result);
    }
    return status;
}

AevumDeviceStatus gfx_copper_commit(uint32_t *display_frame)
{
    AevumDeviceStatus status = gfx_copper_idle(gfx_copper_draft.domain);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (!gfx_copper_draft.open || (display_frame && (gfx_copper_draft.domain == AEVUM_GFX_COPPER_SCENE ||
                                          !gfx_word_pointer(display_frame)))) {
        return AEVUM_DEVICE_INVALID;
    }

    uint32_t domain = gfx_copper_draft.domain;
    if (GFX_V2() && domain == AEVUM_GFX_COPPER_SCENE) {
        return gfx2_copper_select(true);
    }
    uint32_t requested = *gfx_copper_selector(domain);
    uint32_t effective = domain == AEVUM_GFX_COPPER_DISPLAY ?
                             (*AEVUM_DISPLAY_COPPER_STATUS & COPPER_SELECTED) : 0u;
    uint32_t bank = gfx_copper_choose_bank(requested, effective);
    gfx_copper_draft.words[gfx_copper_draft.count * 2u] = 0;
    gfx_copper_draft.words[gfx_copper_draft.count * 2u + 1u] = 0;
    status = write_list(domain, bank, requested);
    if (status == AEVUM_DEVICE_OK) {
        /* Check the same requested selector again, with IE held through the final selection. */
        uint32_t enabled = gfx_irq_save();
        uint32_t next = AEVUM_COPPER_ENABLE | (bank << 1);
        status = gfx_copper_check_bank(domain, requested, next);
        uint32_t frame = *AEVUM_VIDEO_FRAME;
        if (status == AEVUM_DEVICE_OK) {
            *gfx_copper_selector(domain) = next;
            frame = *AEVUM_VIDEO_FRAME;
            gfx_copper_draft.open = false;
        }
        gfx_irq_restore(enabled);
        if (status == AEVUM_DEVICE_OK && domain == AEVUM_GFX_COPPER_DISPLAY) {
            return wait_display(next, frame, display_frame);
        }
    }
    return status;
}

AevumDeviceStatus gfx_copper_disable(uint32_t domain, uint32_t *display_frame)
{
    if (domain > AEVUM_GFX_COPPER_DISPLAY ||
        (display_frame && (domain == AEVUM_GFX_COPPER_SCENE || !gfx_word_pointer(display_frame)))) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = gfx_copper_idle(domain);
    if (status == AEVUM_DEVICE_OK && GFX_V2() && domain == AEVUM_GFX_COPPER_SCENE) {
        return gfx2_copper_select(false);
    }
    return status == AEVUM_DEVICE_OK ? select_copper(domain, 0, display_frame) : status;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
