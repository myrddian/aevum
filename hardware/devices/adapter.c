/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "adapter.h"

#include "disk.h"
#include "graphics_layout.h"

/* The adapter part follows every other part of the payload, so it starts after VRAM and any PCM store on a V2
 * machine and after the sequencer words on a V1 machine. */
uint32_t adapter_offset(const uint8_t *state)
{
    if (graphics_is_v2(state)) {
        uint32_t pcm = graphics_is_compact(state) ? CONS32_COMPACT_PCM_BYTES : 0;
        return gfx2_offset_vram(state) + reg_read(state, VRAM_BYTES) + pcm;
    }
    return CONS32_ADAPTER_OFFSET;
}

uint32_t adapter_read(const uint8_t *state, uint32_t word)
{
    return le_read(state + adapter_offset(state) + 4 * word);
}

void adapter_write(uint8_t *state, uint32_t word, uint32_t value)
{
    le_write(state + adapter_offset(state) + 4 * word, value);
}

bool adapter_engaged(const uint8_t *state)
{
    uint32_t value = adapter_read(state, ADAPTER_STATE);
    return value == ADAPTER_BUSY || value == ADAPTER_DATA;
}

static uint64_t start(uint8_t *state)
{
    if (reg_read(state, DISK_STATUS) == DISK_BUSY) {
        return BUS_REFUSAL(BUSY);
    }
    adapter_write(state, ADAPTER_ACTIVE, adapter_read(state, ADAPTER_TARGET));
    adapter_write(state, ADAPTER_STATE, ADAPTER_BUSY);
    adapter_write(state, ADAPTER_RESIDUE, 0);
    adapter_write(state, ADAPTER_PHASE, PHASE_COMMAND);
    reg_write(state, ADAPTER_WAIT, 2);
    return CONS32_BUS_READY;
}

static uint64_t issue(uint8_t *state, uint32_t data)
{
    uint32_t current = adapter_read(state, ADAPTER_STATE);
    if (data < ISSUE_START || data > ISSUE_RELEASE ||
        (data == ISSUE_CONTINUE && current != ADAPTER_DATA)) {
        return BUS_REFUSAL(VALUE);
    }
    if (current == ADAPTER_BUSY || (data == ISSUE_START && current == ADAPTER_DATA)) {
        return BUS_REFUSAL(BUSY);
    }
    if (data == ISSUE_START) {
        return start(state);
    }
    if (data == ISSUE_RELEASE) {
        adapter_write(state, ADAPTER_PHASE, PHASE_NONE);
        adapter_write(state, ADAPTER_STATE, ADAPTER_IDLE);
        return CONS32_BUS_READY;
    }
    adapter_write(state, ADAPTER_LBA, adapter_read(state, ADAPTER_LBA) + 1);
    adapter_write(state, ADAPTER_STATE, ADAPTER_BUSY);
    adapter_block_start(state, 2);
    return CONS32_BUS_READY;
}

static uint64_t read_register(const uint8_t *state, uint32_t address)
{
    switch (address) {
    case ADAPTER_ISSUE_ADDRESS:
        return BUS_REFUSAL(DIRECTION);
    case ADAPTER_ISSUE_ADDRESS + 4:
        return CONS32_BUS_READY | adapter_read(state, ADAPTER_STATE);
    case ADAPTER_ISSUE_ADDRESS + 8:
        return CONS32_BUS_READY | adapter_read(state, ADAPTER_STATUS);
    case ADAPTER_ISSUE_ADDRESS + 12:
        return CONS32_BUS_READY | adapter_read(state, ADAPTER_RESIDUE);
    default:
        return CONS32_BUS_READY | adapter_read(state, (address - ADAPTER_TARGET_ADDRESS) / 4);
    }
}

/* TARGET and the CDB words are the first four adapter words; the bus decoder checks lanes. */
uint64_t adapter_register_access(uint8_t *state, uint32_t address, bool write, uint32_t data)
{
    if (!write) {
        return read_register(state, address);
    }
    if (address > ADAPTER_ISSUE_ADDRESS) {
        return BUS_REFUSAL(DIRECTION);
    }
    if (address == ADAPTER_ISSUE_ADDRESS) {
        return issue(state, data);
    }
    if (address == ADAPTER_TARGET_ADDRESS && data >= ADAPTER_TARGETS) {
        return BUS_REFUSAL(VALUE);
    }
    if (adapter_engaged(state)) {
        return BUS_REFUSAL(BUSY);
    }
    adapter_write(state, (address - ADAPTER_TARGET_ADDRESS) / 4, data);
    return CONS32_BUS_READY;
}

/* Clears the command registers and any host request. The slots are media, which reset keeps. */
void adapter_reset(uint8_t *state)
{
    for (uint32_t word = ADAPTER_TARGET; word <= ADAPTER_BLOCKS; word++) {
        adapter_write(state, word, 0);
    }
    adapter_write(state, ADAPTER_REPLY_ERROR, 0);
    reg_write(state, ADAPTER_WAIT, 0);
    reg_write(state, ADAPTER_REQUEST, 0);
}

void adapter_tick(uint8_t *state)
{
    uint32_t wait = reg_read(state, ADAPTER_WAIT);
    reg_write(state, ADAPTER_WAIT, wait - 1);
    if (wait != 1) {
        return;
    }
    if (adapter_read(state, ADAPTER_PHASE) == PHASE_COMMAND) {
        adapter_command(state);
    } else {
        adapter_block_end(state);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
