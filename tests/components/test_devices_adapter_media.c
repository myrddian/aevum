/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "adapter_test.h"

#include <string.h>

#define WINDOW_OFFSET (CONS32_FRAME_BYTES + 1024)

static uint8_t *resident_block(uint8_t *state, uint32_t lba)
{
    return state + CONS32_DISK_OFFSET + lba * CONS32_SECTOR_BYTES;
}

static void fill(uint8_t *bytes, uint8_t seed)
{
    for (uint32_t index = 0; index < CONS32_SECTOR_BYTES; index++) {
        bytes[index] = (uint8_t)(seed + index);
    }
}

static bool window_is(uint8_t *state, const uint8_t *bytes)
{
    return memcmp(state + WINDOW_OFFSET, bytes, CONS32_SECTOR_BYTES) == 0;
}

/* READ and WRITE of three and two blocks on the resident medium, one block step per edge. */
void test_adapter_resident(uint8_t *state)
{
    static const uint8_t read3[12] = {0x28, 0, 0, 0, 0, 5, 0, 0, 3};
    static const uint8_t write2[12] = {0x2a, 0, 0, 0, 0, 10, 0, 0, 2};
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    for (uint32_t lba = 5; lba < 8; lba++) {
        fill(resident_block(state, lba), (uint8_t)(lba * 3));
    }
    assert(run_command(state, 0, read3) == BUSY);
    assert(word(state, RESIDUE) == 3 * 512);
    tick(state, 1);
    assert(word(state, STATE) == DATA && word(state, RESIDUE) == 2 * 512);
    assert(window_is(state, resident_block(state, 5)) && (word(state, IRQ_PENDING_ADDRESS) & 8u));
    assert(write_word(state, IRQ_ACK_ADDRESS, 8) == CONS32_BUS_READY);
    tick(state, 5);
    assert(word(state, STATE) == DATA && word(state, IRQ_PENDING_ADDRESS) == 0);
    assert(write_word(state, ISSUE, 2) == CONS32_BUS_READY && word(state, STATE) == BUSY);
    tick(state, 2);
    assert(word(state, STATE) == DATA && window_is(state, resident_block(state, 6)));
    assert(write_word(state, ISSUE, 2) == CONS32_BUS_READY);
    tick(state, 2);
    assert(word(state, STATE) == DONE && word(state, STATUS) == GOOD && word(state, RESIDUE) == 0);
    assert(window_is(state, resident_block(state, 7)));

    fill(state + WINDOW_OFFSET, 0x40);
    assert(run_command(state, 0, write2) == BUSY);
    tick(state, 1);
    assert(word(state, STATE) == DATA && window_is(state, resident_block(state, 10)));
    fill(state + WINDOW_OFFSET, 0x90);
    assert(write_word(state, ISSUE, 2) == CONS32_BUS_READY);
    tick(state, 2);
    assert(word(state, STATE) == DONE && word(state, STATUS) == GOOD);
    assert(window_is(state, resident_block(state, 11)) && resident_block(state, 10)[0] == 0x40);

    /* Release abandons the rest of a transfer; the v9 alias then reads target 0's block. */
    assert(run_command(state, 0, read3) == BUSY);
    tick(state, 1);
    assert(write_word(state, ISSUE, 3) == CONS32_BUS_READY && word(state, STATE) == IDLE);
    assert(cons32_disk_service(state, 0));
    assert(write_word(state, DISK + 512, 11) == CONS32_BUS_READY);
    assert(write_word(state, DISK + 520, 1) == CONS32_BUS_READY);
    tick(state, 2);
    assert(word(state, DISK + 516) == 2 && word(state, DISK) == 0x93929190);
    assert(write_word(state, DISK + 520, 0) == CONS32_BUS_READY);
}

/* Answers the pending request after checking it, and returns the tag it used. */
static void answer(uint8_t *state, uint32_t command, uint32_t lba, uint32_t success,
                   const uint8_t *block)
{
    uint32_t target = 0, at = 0, tag = 0;
    assert(cons32_adapter_request(state, &target, &at, &tag, NULL) == command);
    assert(target == 2 && at == lba && tag != 0);
    assert(!cons32_adapter_reply(state, 2, lba, tag + 1, success, block));
    assert(!cons32_adapter_reply(state, 1, lba, tag, success, block));
    assert(cons32_adapter_reply(state, 2, lba, tag, success, block));
    assert(!cons32_adapter_reply(state, 2, lba, tag, success, block));
    assert(!cons32_adapter_request(state, &target, &at, &tag, NULL));
}

static void expect_medium_error(uint8_t *state, uint8_t asc, uint32_t residue)
{
    static const uint8_t request_sense[12] = {0x03, 0, 0, 0, 18};
    assert(word(state, STATE) == DONE && word(state, STATUS) == CHECK);
    assert(word(state, RESIDUE) == residue);
    assert(run_command(state, 2, request_sense) == DONE);
    assert(window_byte(state, 2) == 3 && window_byte(state, 12) == asc);
}

/* A host medium in slot 2: requests, replies, failures and the edge after each reply. */
void test_adapter_host(uint8_t *state)
{
    static const uint8_t ready[12] = {0x00};
    static const uint8_t read2[12] = {0x28, 0, 0, 0, 0, 3, 0, 0, 2};
    static const uint8_t write1[12] = {0x2a, 0, 0, 0, 0, 63, 0, 0, 1};
    uint8_t block[CONS32_SECTOR_BYTES], captured[CONS32_SECTOR_BYTES];
    uint32_t target = 0, lba = 0, tag = 0, sectors = 0, flags = 0;
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    assert(!cons32_adapter_mount(state, 10, 64, 0) && !cons32_adapter_mount(state, 2, 64, 2));
    assert(!cons32_adapter_mount(state, 2, 0, CONS32_MEDIUM_READ_ONLY));
    assert(cons32_adapter_mount(state, 2, 64, 0));
    assert(cons32_adapter_slot(state, 2, &sectors, &flags) && sectors == 64);
    assert(flags == (CONS32_MEDIUM_HOST | CONS32_MEDIUM_ATTENTION));
    assert(cons32_adapter_slot(state, 0, &sectors, &flags) && sectors == 65536 && flags == 0);
    assert(run_command(state, 2, ready) == DONE && word(state, STATUS) == CHECK);
    assert(run_command(state, 2, ready) == DONE && word(state, STATUS) == GOOD);

    assert(run_command(state, 2, read2) == BUSY && !cons32_adapter_mount(state, 3, 8, 0));
    tick(state, 100);
    assert(word(state, STATE) == BUSY && cons32_devices_valid(state));
    fill(block, 0x21);
    answer(state, CONS32_ADAPTER_READ, 3, 1, block);
    assert(cons32_devices_valid(state) && word(state, STATE) == BUSY);
    tick(state, 1);
    assert(word(state, STATE) == DATA && window_is(state, block));
    assert(write_word(state, ISSUE, 2) == CONS32_BUS_READY);
    answer(state, CONS32_ADAPTER_READ, 4, 0, NULL);
    tick(state, 1);
    expect_medium_error(state, 0x11, 512);

    fill(state + WINDOW_OFFSET, 0x77);
    assert(run_command(state, 2, write1) == BUSY);
    assert(cons32_adapter_request(state, &target, &lba, &tag, captured) == CONS32_ADAPTER_WRITE);
    assert(window_is(state, captured) && captured[0] == 0x77);
    answer(state, CONS32_ADAPTER_WRITE, 63, 1, NULL);
    tick(state, 1);
    assert(word(state, STATE) == DONE && word(state, STATUS) == GOOD);
    assert(run_command(state, 2, write1) == BUSY);
    answer(state, CONS32_ADAPTER_WRITE, 63, 0, NULL);
    tick(state, 1);
    expect_medium_error(state, 0x0c, 512);

    /* An eject empties the slot and drops its flags. */
    assert(cons32_adapter_mount(state, 2, 0, 0));
    assert(cons32_adapter_slot(state, 2, &sectors, &flags) && sectors == 0);
    assert(flags == CONS32_MEDIUM_HOST);
    assert(run_command(state, 2, ready) == DONE && word(state, STATUS) == CHECK);
}

/* Reset cancels a host request and keeps the slots; validity rejects reserved bits. */
void test_adapter_reset_and_validity(uint8_t *state)
{
    static const uint8_t read1[12] = {0x28, 0, 0, 0, 0, 0, 0, 0, 1};
    uint32_t target = 0, lba = 0, tag = 0, sectors = 0, flags = 0;
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    assert(cons32_adapter_mount(state, 4, 16, CONS32_MEDIUM_READ_ONLY));
    assert(cons32_adapter_mount(state, 4, 16, CONS32_MEDIUM_READ_ONLY));
    assert(word(state, TARGET) == 0);
    issue(state, 4, read1);
    assert(write_word(state, ISSUE, 3) == FAILURE);
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    assert(word(state, STATE) == IDLE && word(state, TARGET) == 0 && word(state, CDB0) == 0);
    assert(!cons32_adapter_request(state, &target, &lba, &tag, NULL));
    assert(cons32_adapter_slot(state, 4, &sectors, &flags) && sectors == 16);
    assert(flags == (CONS32_MEDIUM_READ_ONLY | CONS32_MEDIUM_HOST | CONS32_MEDIUM_ATTENTION));
    assert(cons32_devices_valid(state));

    uint8_t *part = state + CONS32_ADAPTER_OFFSET;
    part[CONS32_ADAPTER_BYTES - 1] = 1; /* a link FIFO byte, reserved until the link exists */
    assert(!cons32_devices_valid(state));
    part[CONS32_ADAPTER_BYTES - 1] = 0;
    part[4 * 4] = 5; /* STATE */
    assert(!cons32_devices_valid(state));
    part[4 * 4] = 0;
    part[4 * 15] = 0x10 | 0x20; /* a read-only flag on a slot the host never mounted */
    assert(!cons32_devices_valid(state));
    part[4 * 15] = 0x10 | 0x01;
    assert(!cons32_devices_valid(state));
    part[4 * 15] = 0x10;
    assert(cons32_devices_valid(state));
    assert(cons32_adapter_mount(state, 4, 0, 0) && cons32_devices_valid(state));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
