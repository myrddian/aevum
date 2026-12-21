/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_KERNEL_SCSI_H
#define CONS32_KERNEL_SCSI_H

#include <stdbool.h>
#include <stdint.h>

/* The I/O adapter of peripherals v15 (ADR 0074, spec/devices/mmio-v15.md). Targets 0 to 9 are
 * disks of 512-byte blocks, target 0 the boot disk. Each call takes the disk lock, so it never
 * meets a v9 command or a file call half done, and returns 0 or a KERR code: KERR_NOT_FOUND for no
 * adapter, no target or no medium, KERR_INVALID for a request the target refuses, KERR_BUSY, and
 * KERR_IO for every other failure. Only probes retry a unit attention. scsi_sense holds the sense
 * the last call met with CHECK CONDITION, and a zero key when it met none. */
#define SCSI_DISKS 10u
#define SCSI_MAX_BLOCKS 32u
#define SCSI_INQUIRY_BYTES 36u

typedef struct ScsiSense {
    uint8_t key;
    uint8_t asc;
    uint8_t ascq;
} ScsiSense;

/* Set at boot from SYSTEM_FEATURES bit 4 (gfx_device.c). A machine without the register has none. */
extern bool machine_adapter;
extern ScsiSense scsi_sense;

int32_t scsi_test_unit_ready(uint32_t target);
/* Copies the 36 bytes of standard INQUIRY data to data. */
int32_t scsi_inquiry(uint32_t target, uint8_t *data);
/* The disk's size in blocks. */
int32_t scsi_capacity(uint32_t target, uint32_t *blocks);
/* Move 1 to SCSI_MAX_BLOCKS blocks from lba upwards, 128 words each. */
int32_t scsi_read(uint32_t target, uint32_t lba, uint32_t count, uint32_t *words);
int32_t scsi_write(uint32_t target, uint32_t lba, uint32_t count, const uint32_t *words);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
