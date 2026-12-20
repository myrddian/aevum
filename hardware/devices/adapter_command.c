/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "adapter.h"

#include <string.h>

/* The command tick: decodes the CDB in the order of peripherals v15, Commands. */

enum opcode {
    OP_TEST_UNIT_READY = 0x00,
    OP_REQUEST_SENSE = 0x03,
    OP_INQUIRY = 0x12,
    OP_READ_CAPACITY = 0x25,
    OP_READ = 0x28,
    OP_WRITE = 0x2a
};

enum { INQUIRY_BYTES = 36, SENSE_BYTES = 18, CAPACITY_BYTES = 8 };

static uint32_t cdb_byte(const uint8_t *state, uint32_t index)
{
    return adapter_read(state, ADAPTER_CDB + index / 4) >> (8 * (index % 4)) & 0xffu;
}

static uint32_t cdb_big(const uint8_t *state, uint32_t first, uint32_t count)
{
    uint32_t value = 0;
    for (uint32_t index = first; index < first + count; index++) {
        value = value << 8 | cdb_byte(state, index);
    }
    return value;
}

static void put_big(uint8_t *bytes, uint32_t value)
{
    for (uint32_t index = 0; index < 4; index++) {
        bytes[index] = (uint8_t)(value >> (24 - 8 * index));
    }
}

void adapter_finish(uint8_t *state, uint32_t status, uint32_t residue)
{
    adapter_write(state, ADAPTER_STATUS, status);
    adapter_write(state, ADAPTER_RESIDUE, residue);
    adapter_write(state, ADAPTER_PHASE, PHASE_NONE);
    adapter_write(state, ADAPTER_STATE, ADAPTER_DONE);
    irq_raise(state, IRQ_DISK);
}

void adapter_check(uint8_t *state, uint32_t key, uint32_t asc, uint32_t residue)
{
    uint32_t target = adapter_read(state, ADAPTER_ACTIVE);
    adapter_write(state, ADAPTER_SENSE, SENSE_VALID | target << 24 | asc << 8 | key);
    adapter_finish(state, SCSI_CHECK_CONDITION, residue);
}

uint32_t adapter_capacity(const uint8_t *state, uint32_t target)
{
    if (target >= ADAPTER_DISKS) {
        return 0;
    }
    if (target == 0 && !(adapter_read(state, ADAPTER_EXTERNAL) & 1u)) {
        return CONS32_SECTOR_COUNT;
    }
    return adapter_read(state, ADAPTER_SECTORS + target);
}

/* Writes the first min(allocation, size) bytes of data into the buffer and ends GOOD. */
static void respond(uint8_t *state, const uint8_t *data, uint32_t size, uint32_t allocation)
{
    uint32_t count = allocation < size ? allocation : size;
    memcpy(state + SECTOR_OFFSET, data, count);
    adapter_finish(state, SCSI_GOOD, allocation - count);
}

static void inquiry(uint8_t *state)
{
    static const char identity[] = "CONS-32 DISK            0015";
    uint8_t data[INQUIRY_BYTES] = {0x00, 0x80, 0x02, 0x02, INQUIRY_BYTES - 5};
    memcpy(data + 8, identity, INQUIRY_BYTES - 8);
    respond(state, data, INQUIRY_BYTES, cdb_byte(state, 4));
}

/* The latch when it belongs to this target, else a pending attention, else NO SENSE. */
static void request_sense(uint8_t *state)
{
    uint32_t target = adapter_read(state, ADAPTER_ACTIVE);
    uint32_t sense = adapter_read(state, ADAPTER_SENSE);
    uint32_t attention = adapter_read(state, ADAPTER_ATTENTION);
    uint8_t data[SENSE_BYTES] = {0x70, 0, 0, 0, 0, 0, 0, SENSE_BYTES - 8};
    if ((sense & SENSE_VALID) && (sense >> 24 & 0xfu) == target) {
        adapter_write(state, ADAPTER_SENSE, 0);
    } else if (attention >> target & 1u) {
        adapter_write(state, ADAPTER_ATTENTION, attention & ~(UINT32_C(1) << target));
        sense = UINT32_C(0x2800) | SENSE_UNIT_ATTENTION;
    } else {
        sense = 0;
    }
    data[2] = (uint8_t)(sense & 0xfu);
    data[12] = (uint8_t)(sense >> 8);
    data[13] = (uint8_t)(sense >> 16);
    respond(state, data, SENSE_BYTES, cdb_byte(state, 4));
}

static void read_capacity(uint8_t *state, uint32_t capacity)
{
    uint8_t data[CAPACITY_BYTES];
    put_big(data, capacity - 1);
    put_big(data + 4, CONS32_SECTOR_BYTES);
    respond(state, data, CAPACITY_BYTES, CAPACITY_BYTES);
}

static void transfer(uint8_t *state, uint32_t opcode, uint32_t capacity)
{
    uint32_t lba = cdb_big(state, 2, 4);
    uint32_t blocks = cdb_big(state, 7, 2);
    uint32_t requested = blocks * CONS32_SECTOR_BYTES;
    uint32_t target = adapter_read(state, ADAPTER_ACTIVE);
    if (blocks > ADAPTER_MAX_BLOCKS) {
        adapter_check(state, SENSE_ILLEGAL_REQUEST, 0x24, requested);
    } else if (blocks == 0) {
        adapter_finish(state, SCSI_GOOD, 0);
    } else if (lba >= capacity || blocks > capacity - lba) {
        adapter_check(state, SENSE_ILLEGAL_REQUEST, 0x21, requested);
    } else if (opcode == OP_WRITE && (adapter_read(state, ADAPTER_READ_ONLY) >> target & 1u)) {
        adapter_check(state, SENSE_DATA_PROTECT, 0x27, requested);
    } else {
        adapter_write(state, ADAPTER_PHASE, opcode == OP_READ ? PHASE_READ : PHASE_WRITE);
        adapter_write(state, ADAPTER_LBA, lba);
        adapter_write(state, ADAPTER_BLOCKS, blocks);
        adapter_write(state, ADAPTER_RESIDUE, requested);
        adapter_block_start(state, 1);
    }
}

/* The bytes a READ or WRITE requests, which a failed check reports as its residue. */
static uint32_t requested_bytes(const uint8_t *state, uint32_t opcode)
{
    bool moves = opcode == OP_READ || opcode == OP_WRITE;
    return moves ? cdb_big(state, 7, 2) * CONS32_SECTOR_BYTES : 0;
}

static bool opcode_known(uint32_t opcode)
{
    return opcode == OP_TEST_UNIT_READY || opcode == OP_REQUEST_SENSE || opcode == OP_INQUIRY ||
           opcode == OP_READ_CAPACITY || opcode == OP_READ || opcode == OP_WRITE;
}

void adapter_command(uint8_t *state)
{
    uint32_t target = adapter_read(state, ADAPTER_ACTIVE);
    uint32_t opcode = cdb_byte(state, 0);
    uint32_t attention = adapter_read(state, ADAPTER_ATTENTION);
    uint32_t capacity = adapter_capacity(state, target);
    if (target >= ADAPTER_DISKS) {
        adapter_write(state, ADAPTER_PHASE, PHASE_NONE);
        adapter_write(state, ADAPTER_STATE, ADAPTER_TIMEOUT);
        irq_raise(state, IRQ_DISK);
    } else if (!opcode_known(opcode)) {
        adapter_check(state, SENSE_ILLEGAL_REQUEST, 0x20, 0);
    } else if (opcode == OP_INQUIRY) {
        inquiry(state);
    } else if (opcode == OP_REQUEST_SENSE) {
        request_sense(state);
    } else if (attention >> target & 1u) {
        adapter_write(state, ADAPTER_ATTENTION, attention & ~(UINT32_C(1) << target));
        adapter_check(state, SENSE_UNIT_ATTENTION, 0x28, requested_bytes(state, opcode));
    } else if (capacity == 0) {
        adapter_check(state, SENSE_NOT_READY, 0x3a, requested_bytes(state, opcode));
    } else if (opcode == OP_TEST_UNIT_READY) {
        adapter_finish(state, SCSI_GOOD, 0);
    } else if (opcode == OP_READ_CAPACITY) {
        read_capacity(state, capacity);
    } else {
        transfer(state, opcode, capacity);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
