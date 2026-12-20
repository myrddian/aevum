/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "test.h"

#include "../fs.h"
#include "../machine_profile.h"
#include "../scsi.h"
#include "../seq_internal.h"

#include <string.h>

/* The adapter driver (kernel/scsi.c) against target 0's resident medium, which the v9 registers
 * also reach, so each block the adapter moves is checked through the other path. Every reference
 * machine has the adapter; a machine without it must refuse every call. */

#define BLOCKS 3u
#define WORDS 384u /* BLOCKS * 128 */

static uint32_t through_adapter[WORDS];
static uint32_t saved[WORDS];
static uint32_t pattern[WORDS];
static Sector sector;

/* One v9 READ of lba into sector, bypassing disk_read, which uses the adapter where it exists. */
static bool v9_read(uint32_t lba)
{
    volatile uint32_t *buffer = (volatile uint32_t *)CONS32_DISK_BUFFER;
    bool acquired = disk_lock();
    bool good = disk_idle_locked() == 0;
    if (good) {
        *CONS32_DISK_LBA = lba;
        *CONS32_DISK_COMMAND = 1; /* READ */
        good = disk_settle(CONS32_DISK_STATUS) == 2; /* COMPLETE */
    }
    for (uint32_t i = 0; good && i < 128u; i++) {
        sector.words[i] = buffer[i];
    }
    disk_idle_locked();
    disk_unlock(acquired);
    return good;
}

static bool same_as_v9(uint32_t lba, const uint32_t *words, uint32_t count)
{
    for (uint32_t block = 0; block < count; block++) {
        CHECK(v9_read(lba + block));
        CHECK(memcmp(sector.words, words + block * 128u, SECTOR_BYTES) == 0);
    }
    return true;
}

bool test_scsi_detect(void)
{
    uint32_t features = 0;

    if (seq_available()) {
        __builtin_mmio_read32((const volatile uint32_t *)0xF005E018u, &features);
    }
    CHECK(machine_adapter == ((features & CONS32_FEATURE_ADAPTER) != 0));
    /* Every reference machine has the adapter, and the compact MiSTer profile has none yet. */
    CHECK(!seq_available() || machine_adapter != machine_compact);
    if (!machine_adapter) {
        uint32_t blocks = 0;
        CHECK(scsi_test_unit_ready(0) == KERR_NOT_FOUND && scsi_capacity(0, &blocks) == KERR_NOT_FOUND);
    }
    return true;
}

bool test_scsi_target0(void)
{
    uint8_t inquiry[SCSI_INQUIRY_BYTES];
    uint32_t blocks = 0;

    if (!machine_adapter) {
        return true;
    }
    CHECK(scsi_test_unit_ready(0) == 0);
    CHECK(scsi_inquiry(0, inquiry) == 0);
    CHECK(inquiry[0] == 0 && inquiry[1] == 0x80 && memcmp(inquiry + 8, "CONS-32 ", 8) == 0);
    CHECK(scsi_capacity(0, &blocks) == 0 && blocks == disk_sectors());
    CHECK(scsi_read(0, 0, BLOCKS, through_adapter) == 0);
    CHECK(same_as_v9(0, through_adapter, BLOCKS));

    /* Write the last three blocks with a pattern, check them through v9 and put them back. */
    uint32_t last = blocks - BLOCKS;
    for (uint32_t i = 0; i < WORDS; i++) {
        pattern[i] = 0x5c510000u + i;
    }
    CHECK(scsi_read(0, last, BLOCKS, saved) == 0);
    CHECK(scsi_write(0, last, BLOCKS, pattern) == 0);
    CHECK(same_as_v9(last, pattern, BLOCKS));
    CHECK(scsi_write(0, last, BLOCKS, saved) == 0);
    CHECK(same_as_v9(last, saved, BLOCKS));
    return true;
}

bool test_scsi_errors(void)
{
    uint32_t blocks = 0;

    if (!machine_adapter) {
        return true;
    }
    CHECK(scsi_test_unit_ready(12) == KERR_NOT_FOUND && scsi_sense.key == 0);
    CHECK(scsi_test_unit_ready(3) == KERR_NOT_FOUND);
    CHECK(scsi_sense.key == 2 && scsi_sense.asc == 0x3a);
    CHECK(scsi_capacity(0, &blocks) == 0);
    CHECK(scsi_read(0, blocks - 1, 2, through_adapter) == KERR_INVALID);
    CHECK(scsi_sense.key == 5 && scsi_sense.asc == 0x21);
    CHECK(scsi_read(0, 0, 0, through_adapter) == KERR_INVALID);
    CHECK(scsi_read(0, 0, SCSI_MAX_BLOCKS + 1, through_adapter) == KERR_INVALID);
    /* The adapter is idle again, so both paths still work. */
    CHECK(v9_read(0) && *CONS32_DISK_STATUS == 0);
    CHECK(disk_read(0, &sector) == 0);
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
