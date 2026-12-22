/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "device_test.h"

#undef NDEBUG
#include <assert.h>
#include <string.h>

static void external_disk(uint8_t *state)
{
    uint8_t sector[AEVUM_SECTOR_BYTES] = {0x56, 0x34, 0x12};
    uint8_t captured[AEVUM_SECTOR_BYTES];
    uint32_t lba = 0, tag = 0;
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    assert(aevum_disk_service(state, AEVUM_DISK_EXTERNAL));
    assert(write_word(state, DISK + 512, 17) == AEVUM_BUS_READY);
    assert(write_word(state, DISK + 520, 1) == AEVUM_BUS_READY);
    tick(state, 1024);
    assert(read_word(state, DISK + 516) == (AEVUM_BUS_READY | 1));
    assert(aevum_disk_request(state, &lba, &tag, NULL) == 1 && lba == 17);
    assert(!aevum_disk_reply(state, 1, 16, tag, 1, sector));
    assert(!aevum_disk_reply(state, 1, 17, tag, 1, NULL));
    assert(aevum_disk_reply(state, 1, 17, tag, 1, sector));
    assert(!aevum_disk_reply(state, 1, 17, tag, 1, sector));
    assert(read_word(state, DISK) == FAILURE);
    tick(state, 1);
    assert(read_word(state, DISK) == (AEVUM_BUS_READY | 0x123456));
    assert(write_word(state, DISK + 520, 0) == AEVUM_BUS_READY);
    assert(write_word(state, DISK, 0xabcdef) == AEVUM_BUS_READY);
    assert(write_word(state, DISK + 520, 2) == AEVUM_BUS_READY);
    assert(aevum_disk_request(state, &lba, &tag, captured) == 2 && lba == 17);
    assert(captured[0] == 0xef && captured[1] == 0xcd && captured[2] == 0xab);
    assert(aevum_disk_reply(state, 2, 17, tag, 0, NULL));
    tick(state, 1);
    assert(read_word(state, DISK + 516) == (AEVUM_BUS_READY | 4));
    uint8_t *image = state + AEVUM_DISK_OFFSET + 17 * AEVUM_SECTOR_BYTES;
    assert(memcmp(image, sector, sizeof sector) == 0);
    assert(write_word(state, DISK + 520, 2) == AEVUM_BUS_READY);
    assert(!aevum_disk_reply(state, 2, 17, tag, 1, NULL)); /* stale write to the same LBA */
    assert(aevum_disk_request(state, &lba, &tag, NULL) == 2);
    assert(aevum_disk_reply(state, 2, 17, tag, 1, NULL));
    tick(state, 1);
    assert(memcmp(image, captured, sizeof captured) == 0);
    assert(write_word(state, DISK + 520, 1) == AEVUM_BUS_READY);
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    assert(!aevum_disk_reply(state, 1, 17, tag, 1, sector));
    assert(!aevum_disk_request(state, &lba, &tag, NULL));
}

void test_disk(uint8_t *state)
{
    external_disk(state);
    assert(aevum_disk_service(state, 32)); /* Inject a known image response deadline. */
    assert(write_word(state, DISK, 0x12345678) == AEVUM_BUS_READY);
    assert(write_word(state, DISK + 512, 255) == AEVUM_BUS_READY);
    assert(write_word(state, DISK + 520, 2) == AEVUM_BUS_READY);
    assert(read_word(state, DISK) == FAILURE);
    assert(write_word(state, DISK + 512, 0) == FAILURE);
    tick(state, 31);
    assert(read_word(state, DISK + 516) == (AEVUM_BUS_READY | 1));
    assert(state[AEVUM_DISK_OFFSET + 255 * 512] == 0);
    tick(state, 1);
    assert(read_word(state, DISK + 516) == (AEVUM_BUS_READY | 2));
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    assert(read_word(state, DISK) == AEVUM_BUS_READY);
    assert(write_word(state, DISK + 512, 255) == AEVUM_BUS_READY);
    assert(write_word(state, DISK + 520, 1) == AEVUM_BUS_READY);
    tick(state, 32);
    assert(read_word(state, DISK) == (AEVUM_BUS_READY | 0x12345678));
}

void test_disk_last_sector(uint8_t *state)
{
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    assert(AEVUM_SECTOR_COUNT == 65536);
    assert(write_word(state, DISK + 512, 65535) == AEVUM_BUS_READY);
    assert(write_word(state, DISK + 520, 1) == AEVUM_BUS_READY);
    tick(state, 32);
    assert(read_word(state, DISK + 516) == (AEVUM_BUS_READY | 2));
    assert(write_word(state, DISK + 512, 65536) == AEVUM_BUS_READY);
    assert(write_word(state, DISK + 520, 1) == AEVUM_BUS_READY);
    assert(read_word(state, DISK + 516) == (AEVUM_BUS_READY | 3));
}

/* SECTORS: a read-only full word that holds the medium's sector count. */
void test_disk_sectors(uint8_t *state)
{
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    assert(read_word(state, DISK + 524) == (AEVUM_BUS_READY | 65536));
    assert(write_word(state, DISK + 524, 1) == FAILURE);
    assert(read_word(state, DISK + 524) == (AEVUM_BUS_READY | 65536));
    assert(aevum_devices_bus(state, AEVUM_BUS_READ, DISK + 524, 0, 3) == FAILURE);
    assert(aevum_devices_bus(state, AEVUM_BUS_WRITE, DISK + 524, 0, 1) == FAILURE);
    assert(read_word(state, DISK + 528) == AEVUM_BUS_READY); /* TARGET, peripherals v15 */

    assert(write_word(state, DISK + 512, 7) == AEVUM_BUS_READY);
    assert(write_word(state, DISK + 520, 1) == AEVUM_BUS_READY);
    assert(read_word(state, DISK + 524) == (AEVUM_BUS_READY | 65536));
    tick(state, 32);
    assert(read_word(state, DISK + 516) == (AEVUM_BUS_READY | 2));
    assert(read_word(state, DISK + 512) == (AEVUM_BUS_READY | 7));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
