/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include "../include/address_limit.h"
#include <aevum_g2_driver.h>
#include <string.h>

AevumDeviceStatus g2_driver_pp_check(uint32_t caps)
{
    AevumDeviceStatus status;
    uint32_t enabled = g2_guard_begin(&status);
    if (status == AEVUM_DEVICE_OK &&
        (!g2_state.single_raster || (*AEVUM_GFX2_PP_CAPS & caps) != caps)) {
        status = AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }
    g2_guard_end(enabled);
    return status;
}

static uint32_t started, job_edges, download_edges;

AevumDeviceStatus g2_driver_job_start(uint32_t *token)
{
    AevumDeviceStatus status;
    uint32_t enabled = g2_guard_begin(&status);
    if (status == AEVUM_DEVICE_OK &&
        (gfx2_slot_busy() || *AEVUM_GFX2_JOB || AEVUM_GFX2_FRAME_STATE(*AEVUM_GFX2_STATUS))) {
        status = AEVUM_DEVICE_BUSY;
    }
    if (status == AEVUM_DEVICE_OK) {
        status = gfx2_uploads_drained();
    }
    if (status == AEVUM_DEVICE_OK) {
        AEVUM_GFX2_SLOT(GFX2_SLOT_FRAME)[GFX2_FRAME_FLAGS] = GFX2_FRAME_RASTER_VALID;
        started = TimeEdges();
        *AEVUM_GFX2_JOB = 1;
        *token = *AEVUM_GFX2_JOB_TOKEN;
    }
    g2_guard_end(enabled);
    return status;
}

void g2_driver_compute_times(uint32_t *job, uint32_t *download)
{
    *job = job_edges;
    *download = download_edges;
}

/* Called only under the graphics guard. Never consume another owner's job. */
static AevumDeviceStatus check(uint32_t token)
{
    uint32_t state = *AEVUM_GFX2_JOB;
    if (!state || token != *AEVUM_GFX2_JOB_TOKEN) {
        return AEVUM_DEVICE_LOST;
    }
    if (state == 3) {
        *AEVUM_GFX2_JOB = 0;
        return AEVUM_DEVICE_REFUSED;
    }
    return state == 2 ? AEVUM_DEVICE_OK : AEVUM_DEVICE_PENDING;
}

AevumDeviceStatus g2_driver_job_poll(uint32_t token)
{
    AevumDeviceStatus status;
    uint32_t enabled = g2_guard_begin(&status);
    if (status == AEVUM_DEVICE_OK) {
        status = check(token);
    }
    g2_guard_end(enabled);
    return status;
}

/* Ends the job after a download outside the guard, if the token still names it. */
static void stop(uint32_t token)
{
    AevumDeviceStatus status;
    uint32_t enabled = g2_guard_begin(&status);
    if (status == AEVUM_DEVICE_OK && *AEVUM_GFX2_JOB_TOKEN == token) {
        *AEVUM_GFX2_JOB = 0;
    }
    g2_guard_end(enabled);
}

/* A DMA download is a kernel request (ADR 0075, 0076) that waits for the PP's words itself, so
 * it runs after the guard, which only checks the job and starts the download. */
AevumDeviceStatus g2_driver_job_finish(uint32_t token, uint32_t first, uint32_t bytes,
                                        uint8_t *out, uint32_t bank)
{
    /* In user mode the kernel owns the FIFO. Use its bounded DOWNLOAD
     * loop for aligned whole words, including ordinary CPU readbacks. */
    bool dma = bank < 2 || (bytes && !(((uint32_t)out | bytes) & 3u) &&
                            program_limit() == 0xF0000000u && gfx2_upload_direct(out, bytes));
    bool fixed = false;
    bool requested = false;
    uint32_t block[16];
    uint32_t ready = 0;
    uint32_t remaining = 0;
    while (true) {
        if (dma && requested && !remaining && bytes) {
            remaining = g2_dma_plan(out, bytes, fixed);
        }
        uint32_t count = 0;
        uint32_t pull = 0;
        AevumDeviceStatus status;
        uint32_t enabled = g2_guard_begin(&status);
        if (status == AEVUM_DEVICE_OK) {
            status = check(token);
        }
        if (status == AEVUM_DEVICE_OK) {
            if (!bytes) {
                *AEVUM_GFX2_JOB = 0;
            } else if (!requested) {
                fixed = dma && (*AEVUM_GFX2_PP_CAPS & AEVUM_GFX2_CAP_FIXED_DMA);
                ready = TimeEdges();
                *AEVUM_GFX2_JOB_FIRST = first;
                *AEVUM_GFX2_JOB_LENGTH = bytes;
                *AEVUM_GFX2_JOB_DOWNLOAD = token;
                requested = true;
            } else if (dma) {
                pull = remaining < G2_PULL_WORDS ? remaining : G2_PULL_WORDS;
            } else {
                /* A fault can flush the FIFO between successive reads. */
                while (count < 16 && *AEVUM_GFX2_JOB_AVAILABLE) {
                    block[count++] = *AEVUM_GFX2_JOB_DATA;
                }
            }
            if (bytes && (status != AEVUM_DEVICE_OK || count * 4 >= bytes)) {
                *AEVUM_GFX2_JOB = 0;
            }
        }
        g2_guard_end(enabled);
        if (pull) {
            uint32_t moved = 0;
            status = g2_dma_pull(bank, out, pull, &moved);
            if (status == AEVUM_DEVICE_BUSY) {
                status = AEVUM_DEVICE_OK; /* nothing yet: check the job and ask again */
            }
            remaining -= moved;
            count = moved;
            if (status != AEVUM_DEVICE_OK || count * 4 >= bytes) {
                stop(token);
            }
        }
        if (status == AEVUM_DEVICE_PENDING) {
            continue;
        }
        if (!bytes || status != AEVUM_DEVICE_OK) {
            return status;
        }
        if (count) {
            uint32_t copied = count * 4 < bytes ? count * 4 : bytes;
            if (!dma) {
                memcpy(out, block, copied);
            }
            out += copied;
            bytes -= copied;
            if (!bytes) {
                job_edges = ready - started;
                download_edges = TimeEdges() - ready;
                return AEVUM_DEVICE_OK;
            }
        }
    }
}

AevumDeviceStatus g2_driver_compute(uint32_t first, uint32_t bytes, uint8_t *out)
{
    uint32_t token;
    AevumDeviceStatus status = g2_driver_job_start(&token);
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    return g2_driver_job_finish(token, first, bytes, out, 2);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
