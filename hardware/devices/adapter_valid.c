/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "adapter.h"

/* The states a restored adapter part may hold (snapshot format v21). */

#define SLOT_MASK ((UINT32_C(1) << ADAPTER_DISKS) - 1)

static bool reserved_clear(const uint8_t *state)
{
    const uint8_t *part = state + adapter_offset(state);
    for (uint32_t index = 4 * ADAPTER_USED_WORDS; index < CONS32_ADAPTER_BYTES; index++) {
        if (part[index] != 0) {
            return false;
        }
    }
    return true;
}

/* A slot the host never mounted is target 0's resident medium or empty, with no flags. */
static bool slots_valid(const uint8_t *state)
{
    uint32_t external = adapter_read(state, ADAPTER_EXTERNAL);
    uint32_t read_only = adapter_read(state, ADAPTER_READ_ONLY);
    uint32_t attention = adapter_read(state, ADAPTER_ATTENTION);
    if ((external | read_only | attention) & ~SLOT_MASK || (read_only | attention) & ~external) {
        return false;
    }
    for (uint32_t target = 0; target < ADAPTER_DISKS; target++) {
        bool empty = adapter_read(state, ADAPTER_SECTORS + target) == 0;
        bool mounted = external >> target & 1u;
        bool flagged = (read_only | attention) >> target & 1u;
        if ((!mounted && !empty) || (empty && flagged)) {
            return false;
        }
    }
    return true;
}

static bool registers_valid(const uint8_t *state)
{
    uint32_t sense = adapter_read(state, ADAPTER_SENSE);
    uint32_t status = adapter_read(state, ADAPTER_STATUS);
    return adapter_read(state, ADAPTER_TARGET) < ADAPTER_TARGETS &&
           adapter_read(state, ADAPTER_ACTIVE) < ADAPTER_TARGETS &&
           adapter_read(state, ADAPTER_STATE) <= ADAPTER_DATA &&
           (status == SCSI_GOOD || status == SCSI_CHECK_CONDITION || status == SCSI_BUSY) &&
           ((sense & SENSE_VALID) ? (sense & UINT32_C(0x700000f0)) == 0 : sense == 0) &&
           adapter_read(state, ADAPTER_REPLY_ERROR) <= 1 && reg_read(state, ADAPTER_REQUEST) <= 2;
}

/* A transfer's remaining blocks lie on its target's medium, and a host step waits for exactly
 * one of a request or the edge after a reply. */
static bool transfer_valid(const uint8_t *state, uint32_t phase, bool busy)
{
    uint32_t target = adapter_read(state, ADAPTER_ACTIVE);
    uint32_t capacity = adapter_capacity(state, target);
    uint32_t lba = adapter_read(state, ADAPTER_LBA);
    uint32_t blocks = adapter_read(state, ADAPTER_BLOCKS);
    uint32_t wait = reg_read(state, ADAPTER_WAIT);
    uint32_t request = reg_read(state, ADAPTER_REQUEST);
    bool host = adapter_read(state, ADAPTER_EXTERNAL) >> target & 1u;
    bool error = adapter_read(state, ADAPTER_REPLY_ERROR) != 0;
    if (blocks == 0 || blocks > ADAPTER_MAX_BLOCKS || lba >= capacity || blocks > capacity - lba) {
        return false;
    }
    if (!busy) {
        return wait == 0 && request == 0 && !error;
    }
    if (!host) {
        return request == 0 && !error && (wait == 1 || wait == 2);
    }
    if (request != 0) {
        return wait == 0 && !error && request == (phase == PHASE_READ ? 1u : 2u) &&
               adapter_read(state, ADAPTER_TAG) != 0;
    }
    return wait == 1;
}

static bool command_valid(const uint8_t *state)
{
    uint32_t current = adapter_read(state, ADAPTER_STATE);
    uint32_t phase = adapter_read(state, ADAPTER_PHASE);
    uint32_t wait = reg_read(state, ADAPTER_WAIT);
    bool quiet = wait == 0 && reg_read(state, ADAPTER_REQUEST) == 0 &&
                 adapter_read(state, ADAPTER_REPLY_ERROR) == 0;
    switch (current) {
    case ADAPTER_BUSY:
        if (phase == PHASE_COMMAND) {
            return (wait == 1 || wait == 2) && reg_read(state, ADAPTER_REQUEST) == 0 &&
                   adapter_read(state, ADAPTER_REPLY_ERROR) == 0;
        }
        return (phase == PHASE_READ || phase == PHASE_WRITE) && transfer_valid(state, phase, true);
    case ADAPTER_DATA:
        return (phase == PHASE_READ || phase == PHASE_WRITE) && transfer_valid(state, phase, false);
    default:
        return phase == PHASE_NONE && quiet;
    }
}

bool adapter_state_valid(const uint8_t *state)
{
    if (!adapter_present(state)) {
        return adapter_read(state, ADAPTER_STATE) == ADAPTER_IDLE && reg_read(state, ADAPTER_WAIT) == 0 &&
               reg_read(state, ADAPTER_REQUEST) == 0 && adapter_read(state, ADAPTER_EXTERNAL) == 0;
    }
    return registers_valid(state) && slots_valid(state) && reserved_clear(state) &&
           command_valid(state);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
