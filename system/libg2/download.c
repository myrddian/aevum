/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "internal.h"
#include <cons32_compact.h>

/* Legacy COPY increments both addresses. Each one-word descriptor
 * therefore points back at the very same destructive FIFO register.
 * Reuse a plan for a stable destination. Rebase every 256 words. */
static uint32_t descriptors[256][4];
static uint32_t commands[17][2];
static uint32_t base, planned;
static uint32_t burst[4];
static uint32_t stream[4] = {CONS32_COMPACT_OP_COPY << 28, CONS32_COMPACT_FIXED_SOURCE, 0, 0};
static bool fixed_source;

uint32_t g2_dma_plan(uint8_t *out, uint32_t bytes, bool fixed)
{
    fixed_source = fixed;
    if (fixed) {
        return bytes / 4;
    }
    uint32_t words = bytes > 1024 ? 256 : bytes / 4;
    uint32_t address = (uint32_t)out;
    if (address != base) {
        base = address;
        planned = 0;
    }
    for (uint32_t i = planned; i < words; i++) {
        descriptors[i][0] = (uint32_t)CONS32_GFX2_JOB_DATA;
        descriptors[i][1] = base + 4 * i;
        descriptors[i][2] = 1;
        descriptors[i][3] = 0;
        if (i < 16) {
            commands[i][0] = (CONS32_COMPACT_OP_COPY << 28) | i;
        }
    }
    if (words > planned) {
        planned = words;
    }
    return words;
}

/* Already guarded. Issue only a ready burst so no list ever waits on an
 * empty FIFO. Keep the list inside the guard to prevent handover, task
 * exit or stack reuse while the engine owns a RAM destination. */
Cons32DeviceStatus g2_dma_pull(uint32_t bank, uint8_t *out, uint32_t words)
{
    uint32_t state = *CONS32_COMPACT_STATUS(bank) & 15;
    if (state == 1 || state == 2 || *CONS32_COMPACT_EVENTS(bank)) {
        return CONS32_DEVICE_BUSY;
    }
    uint32_t saved = 0;
    if (fixed_source) {
        burst[0] = (uint32_t)CONS32_GFX2_JOB_DATA;
        burst[1] = (uint32_t)out;
        burst[2] = words;
        *CONS32_COMPACT_LIST(bank) = (uint32_t)stream;
        *CONS32_COMPACT_PAIRS(bank) = 2;
        *CONS32_COMPACT_DESCRIPTORS(bank) = (uint32_t)burst;
        *CONS32_COMPACT_COUNT(bank) = 1;
    } else {
        uint32_t offset = ((uint32_t)out - base) / 4;
        saved = commands[words][0];
        commands[words][0] = 0;
        *CONS32_COMPACT_LIST(bank) = (uint32_t)commands;
        *CONS32_COMPACT_PAIRS(bank) = words + 1;
        *CONS32_COMPACT_DESCRIPTORS(bank) = (uint32_t)&descriptors[offset][0];
        *CONS32_COMPACT_COUNT(bank) = words;
    }
    *CONS32_COMPACT_COMMAND(bank) = 1;
    /* Bound a stalled engine separately from the unguarded FIFO wait. */
    for (uint32_t poll = 0; poll < 256; poll++) {
        state = *CONS32_COMPACT_STATUS(bank) & 15;
        if (state >= 9) {
            break;
        }
    }
    if (state < 9) {
        *CONS32_COMPACT_COMMAND(bank) = 2;
    }
    *CONS32_COMPACT_ACK(bank) = 7u << 16;
    if (!fixed_source) {
        commands[words][0] = saved;
    }
    return state == 9 ? CONS32_DEVICE_OK : CONS32_DEVICE_IO;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
