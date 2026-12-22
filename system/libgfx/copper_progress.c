/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "copper.h"

typedef struct CopperWork {
    uint32_t domain, requested, selection, bank, count, offset;
} CopperWork;

static CopperWork work;

static AevumDeviceStatus begin(uint32_t domain, bool commit)
{
    AevumDeviceStatus status = gfx_copper_begin_idle(domain);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (GFX_V2() && domain == AEVUM_GFX_COPPER_SCENE) {
        return gfx2_copper_select(commit);
    }
    work.domain = domain;
    work.requested = *gfx_copper_selector(domain);
    work.count = 0;
    work.offset = 0;
    work.selection = 0;
    if (commit) {
        uint32_t effective = domain == AEVUM_GFX_COPPER_DISPLAY ?
                                 (*AEVUM_DISPLAY_COPPER_STATUS & COPPER_SELECTED) : 0u;
        work.bank = gfx_copper_choose_bank(work.requested, effective);
        work.selection = AEVUM_COPPER_ENABLE | (work.bank << 1);
        work.count = 2u * (gfx_copper_draft.count + 1u);
        gfx_copper_draft.words[work.count - 2u] = 0;
        gfx_copper_draft.words[work.count - 1u] = 0;
    }
    gfx_job_begin(GFX_COPPER);
    return AEVUM_DEVICE_PENDING;
}

AevumDeviceStatus gfx_copper_commit_begin(void)
{
    if (!gfx_copper_draft.open) {
        return AEVUM_DEVICE_INVALID;
    }
    return begin(gfx_copper_draft.domain, true);
}

AevumDeviceStatus gfx_copper_off_begin(uint32_t domain)
{
    if (domain > AEVUM_GFX_COPPER_DISPLAY) {
        return AEVUM_DEVICE_INVALID;
    }
    return begin(domain, false);
}

static AevumDeviceStatus selected(GfxJob *job)
{
    uint32_t enabled = gfx_irq_save();
    AevumDeviceStatus status = work.count == 0 ? gfx_copper_emit_guard(work.domain) :
        gfx_copper_check_bank(work.domain, work.requested, work.selection);
    if (status == AEVUM_DEVICE_OK && *gfx_copper_selector(work.domain) != work.requested) {
        status = AEVUM_DEVICE_CONFLICT;
    }
    if (status == AEVUM_DEVICE_OK) {
        *gfx_copper_selector(work.domain) = work.selection;
        job->epoch = *AEVUM_VIDEO_FRAME;
        if (work.count != 0) {
            gfx_copper_draft.open = false;
        }
    }
    gfx_irq_restore(enabled);
    if (status == AEVUM_DEVICE_OK && work.domain == AEVUM_GFX_COPPER_DISPLAY) {
        job->admitted = true;
        job->wait = AEVUM_GFX_WAIT_FRAME;
        return AEVUM_DEVICE_PENDING;
    }
    return status;
}

static AevumDeviceStatus write_batch(void)
{
    uint32_t end = work.offset + GFX_BATCH;
    if (end > work.count) {
        end = work.count;
    }
    volatile uint32_t *target = work.domain == AEVUM_GFX_COPPER_DISPLAY ?
                                    AEVUM_DISPLAY_COPPER_BANK(work.bank) :
                                    AEVUM_SCENE_COPPER_BANK(work.bank);
    uint32_t enabled = gfx_irq_save();
    AevumDeviceStatus status = gfx_copper_check_bank(work.domain, work.requested, work.selection);
    if (status == AEVUM_DEVICE_OK) {
        while (work.offset < end) {
            target[work.offset] = gfx_copper_draft.words[work.offset];
            work.offset++;
        }
    }
    gfx_irq_restore(enabled);
    return status == AEVUM_DEVICE_OK ? AEVUM_DEVICE_PENDING : status;
}

AevumDeviceStatus gfx_copper_step(void)
{
    GfxJob *job = &gfx_state.job;
    if (job->admitted) {
        AevumDeviceStatus status =
            gfx_copper_poll_display(work.selection, job->epoch, &job->result);
        if (status == AEVUM_DEVICE_PENDING) {
            job->wait = AEVUM_GFX_WAIT_FRAME;
        }
        return status;
    }
    return work.offset < work.count ? write_batch() : selected(job);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
