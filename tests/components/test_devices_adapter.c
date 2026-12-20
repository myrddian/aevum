/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "adapter_test.h"

#include <stdio.h>
#include <string.h>

/* Every command and every sense row of peripherals v15 that needs no block step, in order. Slot 1
 * holds a read-only host medium of 100 blocks and slot 3 is empty. */
typedef struct {
    const char *name;
    uint32_t target;
    uint8_t cdb[12];
    uint32_t state, status, residue;
    uint8_t key, asc;
} Case;

static const Case cases[] = {
    {"TEST UNIT READY on the resident medium", 0, {0x00}, DONE, GOOD, 0, 0, 0},
    {"Target 12 does not exist", 12, {0x00}, TIMEOUT, GOOD, 0, 0, 0},
    {"Target 15 has no link yet", 15, {0x00}, TIMEOUT, GOOD, 0, 0, 0},
    {"Unknown opcode", 0, {0x55}, DONE, CHECK, 0, 5, 0x20},
    {"INQUIRY passes a pending attention", 1, {0x12, 0, 0, 0, 36}, DONE, GOOD, 0, 0, 0},
    {"Attention after a mount", 1, {0x00}, DONE, CHECK, 0, 6, 0x28},
    {"The attention is consumed", 1, {0x00}, DONE, GOOD, 0, 0, 0},
    {"Empty slot", 3, {0x00}, DONE, CHECK, 0, 2, 0x3a},
    {"READ on an empty slot", 3, {0x28, 0, 0, 0, 0, 0, 0, 0, 1}, DONE, CHECK, 512, 2, 0x3a},
    {"READ CAPACITY", 1, {0x25}, DONE, GOOD, 0, 0, 0},
    {"READ of 33 blocks", 1, {0x28, 0, 0, 0, 0, 0, 0, 0, 33}, DONE, CHECK, 33 * 512, 5, 0x24},
    {"READ of no blocks", 1, {0x28, 0, 0, 0, 0, 200, 0, 0, 0}, DONE, GOOD, 0, 0, 0},
    {"READ past the last block", 1, {0x28, 0, 0, 0, 0, 99, 0, 0, 2}, DONE, CHECK, 1024, 5, 0x21},
    {"READ at the capacity", 1, {0x28, 0, 0, 0, 0, 100, 0, 0, 1}, DONE, CHECK, 512, 5, 0x21},
    {"READ at LBA FFFFFFFF", 0, {0x28, 0, 0xff, 0xff, 0xff, 0xff, 0, 0, 1}, DONE, CHECK, 512, 5,
     0x21},
    {"WRITE to a read-only medium", 1, {0x2a, 0, 0, 0, 0, 0, 0, 0, 1}, DONE, CHECK, 512, 7, 0x27},
    {"INQUIRY with a short allocation", 0, {0x12, 0, 0, 0, 8}, DONE, GOOD, 0, 0, 0},
    {"INQUIRY with a long allocation", 0, {0x12, 0, 0, 0, 40}, DONE, GOOD, 4, 0, 0},
};

/* REQUEST SENSE returns the latched sense once, then NO SENSE. */
static void expect_sense(uint8_t *state, uint32_t target, uint8_t key, uint8_t asc)
{
    static const uint8_t request_sense[12] = {0x03, 0, 0, 0, 18};
    for (uint32_t pass = 0; pass < 2; pass++) {
        assert(run_command(state, target, request_sense) == DONE);
        assert(word(state, STATUS) == GOOD && word(state, RESIDUE) == 0);
        assert(window_byte(state, 0) == 0x70 && window_byte(state, 7) == 10);
        assert(window_byte(state, 2) == (pass ? 0 : key));
        assert(window_byte(state, 12) == (pass ? 0 : asc) && window_byte(state, 13) == 0);
    }
}

static void expect_returned_data(uint8_t *state, const Case *row)
{
    if (row->cdb[0] == 0x25) {
        static const uint8_t capacity[8] = {0, 0, 0, 99, 0, 0, 2, 0};
        for (uint32_t index = 0; index < 8; index++) {
            assert(window_byte(state, index) == capacity[index]);
        }
    }
    if (row->cdb[0] == 0x12) {
        static const char identity[] = "CONS-32 DISK            0015";
        uint32_t count = row->cdb[4] < 36 ? row->cdb[4] : 36;
        assert(window_byte(state, 0) == 0x00 && window_byte(state, 1) == 0x80);
        assert(window_byte(state, 2) == 2 && window_byte(state, 3) == 2);
        assert(count < 5 || window_byte(state, 4) == 31);
        for (uint32_t index = 8; index < count; index++) {
            assert(window_byte(state, index) == (uint8_t)identity[index - 8]);
        }
        assert(window_byte(state, count) == 0xa5); /* The rest of the buffer is unchanged. */
    }
}

void test_adapter_commands(uint8_t *state)
{
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    assert(cons32_adapter_mount(state, 1, 100, CONS32_MEDIUM_READ_ONLY));
    for (size_t index = 0; index < sizeof cases / sizeof cases[0]; index++) {
        const Case *row = &cases[index];
        memset(state + CONS32_FRAME_BYTES + 1024, 0xa5, CONS32_SECTOR_BYTES);
        uint32_t ended = run_command(state, row->target, row->cdb);
        if (ended != row->state || word(state, STATUS) != row->status ||
            word(state, RESIDUE) != row->residue) {
            fprintf(stderr, "adapter case %zu (%s): state %u status %u residue %u\n", index,
                    row->name, ended, word(state, STATUS), word(state, RESIDUE));
            assert(0);
        }
        assert((word(state, IRQ_PENDING_ADDRESS) & 8u) != 0);
        assert(write_word(state, IRQ_ACK_ADDRESS, 8) == CONS32_BUS_READY);
        expect_returned_data(state, row);
        if (row->state == DONE && row->status == CHECK) {
            expect_sense(state, row->target, row->key, row->asc);
        }
    }
}

/* Width, direction, value and busy refusals, checked in that order, and the holes. */
void test_adapter_refusals(uint8_t *state)
{
    static const uint8_t read_block[12] = {0x28, 0, 0, 0, 0, 7, 0, 0, 2};
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    assert(cons32_disk_service(state, 0));
    assert(strict(state, CONS32_BUS_WRITE, TARGET, 3, 3) == refused(CONS32_REFUSAL_WIDTH));
    assert(strict(state, CONS32_BUS_READ, ISSUE, 0, 15) == refused(CONS32_REFUSAL_DIRECTION));
    assert(strict(state, CONS32_BUS_WRITE, STATE, 0, 15) == refused(CONS32_REFUSAL_DIRECTION));
    assert(strict(state, CONS32_BUS_WRITE, RESIDUE, 0, 15) == refused(CONS32_REFUSAL_DIRECTION));
    assert(strict(state, CONS32_BUS_WRITE, TARGET, 16, 15) == refused(CONS32_REFUSAL_VALUE));
    assert(strict(state, CONS32_BUS_WRITE, ISSUE, 0, 15) == refused(CONS32_REFUSAL_VALUE));
    assert(strict(state, CONS32_BUS_WRITE, ISSUE, 4, 15) == refused(CONS32_REFUSAL_VALUE));
    assert(strict(state, CONS32_BUS_WRITE, ISSUE, 2, 15) == refused(CONS32_REFUSAL_VALUE));
    assert(read_word(state, DISK + 0x230) == FAILURE && read_word(state, DISK + 0xffc) == FAILURE);
    assert(write_word(state, ISSUE, 3) == CONS32_BUS_READY && word(state, STATE) == IDLE);

    issue(state, 0, read_block);
    assert(word(state, TARGET) == 0 && word(state, CDB0) == 0x28);
    assert(strict(state, CONS32_BUS_WRITE, TARGET, 1, 15) == refused(CONS32_REFUSAL_BUSY));
    assert(strict(state, CONS32_BUS_WRITE, CDB0 + 8, 1, 15) == refused(CONS32_REFUSAL_BUSY));
    assert(strict(state, CONS32_BUS_WRITE, ISSUE, 1, 15) == refused(CONS32_REFUSAL_BUSY));
    assert(strict(state, CONS32_BUS_WRITE, ISSUE, 3, 15) == refused(CONS32_REFUSAL_BUSY));
    assert(strict(state, CONS32_BUS_READ, DISK, 0, 15) == refused(CONS32_REFUSAL_BUSY));
    assert(strict(state, CONS32_BUS_WRITE, DISK + 520, 1, 15) == refused(CONS32_REFUSAL_BUSY));
    assert(strict(state, CONS32_BUS_WRITE, DISK + 512, 1, 15) == refused(CONS32_REFUSAL_BUSY));
    assert(word(state, DISK + 524) == 65536);
    tick(state, 3);
    assert(word(state, STATE) == DATA);
    assert(strict(state, CONS32_BUS_WRITE, TARGET, 1, 15) == refused(CONS32_REFUSAL_BUSY));
    assert(strict(state, CONS32_BUS_WRITE, ISSUE, 1, 15) == refused(CONS32_REFUSAL_BUSY));
    assert(strict(state, CONS32_BUS_WRITE, DISK + 520, 1, 15) == refused(CONS32_REFUSAL_BUSY));
    assert(strict(state, CONS32_BUS_READ, DISK, 0, 15) == CONS32_BUS_READY);
    assert(write_word(state, ISSUE, 3) == CONS32_BUS_READY && word(state, STATE) == IDLE);

    /* The v9 controller holds the buffer: ISSUE 1 waits for it. */
    assert(write_word(state, DISK + 512, 7) == CONS32_BUS_READY);
    assert(write_word(state, DISK + 520, 1) == CONS32_BUS_READY);
    assert(strict(state, CONS32_BUS_WRITE, ISSUE, 1, 15) == refused(CONS32_REFUSAL_BUSY));
    tick(state, 2);
    assert(word(state, DISK + 516) == 2 && write_word(state, ISSUE, 1) == CONS32_BUS_READY);
    tick(state, 4);
    assert(write_word(state, ISSUE, 3) == CONS32_BUS_READY);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
