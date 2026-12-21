/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "fs.h"
#include "cons32.h"
#include <string.h>

/* Read-only boot path for ADR 0074. The image buffer is in loader BSS
 * so the placement check also protects it during relocation. */
#define IMAGE_BYTES (1024u * 1024u)
uint32_t kernel_object_words[IMAGE_BYTES / 4u];
uint32_t kernel_object_bytes;

static uint32_t sectors;
static Sector directory, table;
static uint32_t cached;
enum { BUSY = 1, DONE = 2, START = 1, RELEASE = 3 };

uint32_t disk_sectors(void)
{
    return sectors;
}

/* Only single-block commands. The response is consumed before RELEASE. */
static bool command(uint32_t opcode, uint32_t lba, uint32_t *data, uint32_t words)
{
    *CONS32_SCSI_TARGET = 0;
    *CONS32_SCSI_CDB0 = opcode | (lba >> 24) << 16 | (lba >> 16) << 24;
    *CONS32_SCSI_CDB1 = ((lba >> 8) & 255u) | ((lba & 255u) << 8);
    *CONS32_SCSI_CDB2 = opcode == 0x28u ? 1u : 0u;
    *CONS32_SCSI_ISSUE = START;
    while (*CONS32_SCSI_STATE == BUSY) {
    }
    bool ok = *CONS32_SCSI_STATE == DONE && *CONS32_SCSI_STATUS == 0;
    if (ok && words) {
        volatile uint32_t *window = (volatile uint32_t *)CONS32_DISK_BUFFER;
        for (uint32_t i = 0; i < words; i++) {
            data[i] = window[i];
        }
    }
    *CONS32_SCSI_ISSUE = RELEASE;
    return ok;
}

static int32_t mount(void)
{
    uint32_t cap[2];
    /* The ROM downloads can precede S0. TEST UNIT READY also
     * consumes the first UNIT ATTENTION after the host mount. */
    while (!command(0, 0, NULL, 0)) {
    }
    if (!command(0x25u, 0, cap, 2) || !command(0x28u, 0, directory.words, 128)) {
        return KERR_IO;
    }
    uint32_t last = cap[0];
    sectors = ((last << 24) | ((last & 0xff00u) << 8) |
               ((last >> 8) & 0xff00u) | (last >> 24)) + 1u;
    cached = 0;
    if (!geometry_is_fat3(&directory) || geometry_read(&directory)) {
        return KERR_CORRUPT;
    }
    return 0;
}

/* The exact number of sectors and a final END reject short, cyclic
 * and overlong chains, including a loop inside an otherwise valid file. */
static int32_t read_object(uint32_t cluster, uint32_t bytes)
{
    if (!bytes || bytes > IMAGE_BYTES) {
        return KERR_CORRUPT;
    }
    for (uint32_t pos = 0; pos < bytes; pos += SECTOR_BYTES) {
        if (cluster < fat_geometry.data_start || cluster >= fat_geometry.data_end) {
            return KERR_CORRUPT;
        }
        uint32_t sector = fat_geometry.table_start + cluster / 256u;
        if (cached != sector) {
            if (!command(0x28u, sector, table.words, 128)) {
                return KERR_IO;
            }
            cached = sector;
        }
        if (!command(0x28u, cluster, kernel_object_words + pos / 4u, 128)) {
            return KERR_IO;
        }
        cluster = (table.words[(cluster >> 1) & 127u] >> ((cluster & 1u) * 16u)) & 0xffffu;
    }
    kernel_object_bytes = bytes;
    return cluster == FAT_END ? 0 : KERR_CORRUPT;
}

int32_t boot_read_kernel(const char *name)
{
    int32_t status = mount();
    if (status) {
        return status;
    }
    uint8_t padded[NAME_BYTES];
    memset(padded, 0, sizeof padded);
    memcpy(padded, name, strlen(name));
    for (uint32_t i = 0; i < FAT_ROOT_SECTORS; i++) {
        if (!command(0x28u, fat_geometry.root_start + i, directory.words, 128)) {
            return KERR_IO;
        }
        for (uint32_t j = 0; j < SECTOR_BYTES; j += ENTRY_BYTES) {
            const uint8_t *raw = directory.bytes + j;
            if (raw[0] == ENTRY_END) {
                return KERR_NOT_FOUND;
            }
            if (entry_name_equal(raw, padded)) {
                DirEntry entry;
                entry_decode(raw, &entry);
                return entry.is_dir ? KERR_INVALID : read_object(entry.cluster, entry.size);
            }
        }
    }
    return KERR_NOT_FOUND;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
