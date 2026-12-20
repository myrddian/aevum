/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "adapter.h"

#include <string.h>

/* Block steps and the host side of the slots. The resident medium serves target 0 until the host
 * mounts a medium there; every other medium is the host's, reached by request and reply. */

static bool external(const uint8_t *state, uint32_t target)
{
    return adapter_read(state, ADAPTER_EXTERNAL) >> target & 1u;
}

/* Starts the step for block LBA: wait edges for the resident medium, or a host request. */
void adapter_block_start(uint8_t *state, uint32_t wait)
{
    if (!external(state, adapter_read(state, ADAPTER_ACTIVE))) {
        reg_write(state, ADAPTER_WAIT, wait);
        return;
    }
    uint32_t tag = adapter_read(state, ADAPTER_TAG) + 1;
    adapter_write(state, ADAPTER_TAG, tag == 0 ? 1u : tag);
    uint32_t phase = adapter_read(state, ADAPTER_PHASE);
    reg_write(state, ADAPTER_REQUEST, phase == PHASE_READ ? 1u : 2u);
}

static void move_resident(uint8_t *state, bool read)
{
    uint8_t *window = state + SECTOR_OFFSET;
    uint8_t *block = state + CONS32_DISK_OFFSET + CONS32_SECTOR_BYTES * adapter_read(state, ADAPTER_LBA);
    if (read) {
        memcpy(window, block, CONS32_SECTOR_BYTES);
    } else {
        memcpy(block, window, CONS32_SECTOR_BYTES);
    }
}

void adapter_block_end(uint8_t *state)
{
    bool read = adapter_read(state, ADAPTER_PHASE) == PHASE_READ;
    if (adapter_read(state, ADAPTER_REPLY_ERROR)) {
        adapter_write(state, ADAPTER_REPLY_ERROR, 0);
        adapter_check(state, SENSE_MEDIUM_ERROR, read ? 0x11 : 0x0c,
                      adapter_read(state, ADAPTER_RESIDUE));
        return;
    }
    if (!external(state, adapter_read(state, ADAPTER_ACTIVE))) {
        move_resident(state, read);
    }
    uint32_t blocks = adapter_read(state, ADAPTER_BLOCKS) - 1;
    adapter_write(state, ADAPTER_BLOCKS, blocks);
    if (blocks == 0) {
        adapter_finish(state, SCSI_GOOD, 0);
        return;
    }
    adapter_write(state, ADAPTER_RESIDUE, blocks * CONS32_SECTOR_BYTES);
    adapter_write(state, ADAPTER_STATE, ADAPTER_DATA);
    irq_raise(state, IRQ_DISK);
}

uint32_t cons32_adapter_mount(uint8_t *state, uint32_t target, uint32_t sectors, uint32_t flags)
{
    if (!adapter_present(state) || target >= ADAPTER_DISKS || flags > CONS32_MEDIUM_READ_ONLY ||
        adapter_engaged(state) || (sectors == 0 && flags != 0)) {
        return 0;
    }
    uint32_t bit = UINT32_C(1) << target;
    uint32_t read_only = adapter_read(state, ADAPTER_READ_ONLY) & ~bit;
    uint32_t attention = adapter_read(state, ADAPTER_ATTENTION) & ~bit;
    adapter_write(state, ADAPTER_EXTERNAL, adapter_read(state, ADAPTER_EXTERNAL) | bit);
    adapter_write(state, ADAPTER_SECTORS + target, sectors);
    adapter_write(state, ADAPTER_READ_ONLY, read_only | (flags ? bit : 0));
    adapter_write(state, ADAPTER_ATTENTION, attention | (sectors ? bit : 0));
    return 1;
}

uint32_t cons32_adapter_request(const uint8_t *state, uint32_t *target, uint32_t *lba,
                                uint32_t *tag, uint8_t *write_block)
{
    uint32_t command = reg_read(state, ADAPTER_REQUEST);
    if (command == 0) {
        return 0;
    }
    *target = adapter_read(state, ADAPTER_ACTIVE);
    *lba = adapter_read(state, ADAPTER_LBA);
    *tag = adapter_read(state, ADAPTER_TAG);
    if (command == CONS32_ADAPTER_WRITE && write_block != NULL) {
        memcpy(write_block, state + SECTOR_OFFSET, CONS32_SECTOR_BYTES);
    }
    return command;
}

uint32_t cons32_adapter_reply(uint8_t *state, uint32_t target, uint32_t lba, uint32_t tag,
                              uint32_t success, const uint8_t *read_block)
{
    uint32_t command = reg_read(state, ADAPTER_REQUEST);
    if (command == 0 || target != adapter_read(state, ADAPTER_ACTIVE) ||
        lba != adapter_read(state, ADAPTER_LBA) || tag != adapter_read(state, ADAPTER_TAG) ||
        success > 1 || (success && command == CONS32_ADAPTER_READ && read_block == NULL)) {
        return 0;
    }
    if (success && command == CONS32_ADAPTER_READ) {
        memcpy(state + SECTOR_OFFSET, read_block, CONS32_SECTOR_BYTES);
    }
    adapter_write(state, ADAPTER_REPLY_ERROR, !success);
    reg_write(state, ADAPTER_REQUEST, 0);
    reg_write(state, ADAPTER_WAIT, 1);
    return 1;
}

uint32_t cons32_adapter_slot(const uint8_t *state, uint32_t target, uint32_t *sectors,
                             uint32_t *flags)
{
    if (!adapter_present(state) || target >= ADAPTER_DISKS) {
        return 0;
    }
    uint32_t bit = UINT32_C(1) << target;
    *sectors = adapter_capacity(state, target);
    *flags = (adapter_read(state, ADAPTER_READ_ONLY) & bit ? CONS32_MEDIUM_READ_ONLY : 0) |
             (adapter_read(state, ADAPTER_EXTERNAL) & bit ? CONS32_MEDIUM_HOST : 0) |
             (adapter_read(state, ADAPTER_ATTENTION) & bit ? CONS32_MEDIUM_ATTENTION : 0);
    return 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
