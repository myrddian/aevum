/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_ADAPTER_H
#define CONS32_ADAPTER_H

/* The I/O adapter of peripherals v15 (spec/devices/mmio-v15.md). */

#include "disk.h"
#include "internal.h"

#define ADAPTER_DISKS UINT32_C(10)
#define ADAPTER_TARGETS UINT32_C(16)
#define ADAPTER_MAX_BLOCKS UINT32_C(32)

enum adapter_state { ADAPTER_IDLE, ADAPTER_BUSY, ADAPTER_DONE, ADAPTER_TIMEOUT, ADAPTER_DATA };
enum adapter_issue { ISSUE_START = 1, ISSUE_CONTINUE, ISSUE_RELEASE };
enum adapter_phase { PHASE_NONE, PHASE_COMMAND, PHASE_READ, PHASE_WRITE };

/* Words of the adapter part of the device payload (format v21). Words past ADAPTER_SECTORS +
 * ADAPTER_DISKS, and the link FIFO bytes after the words, are reserved and zero. */
enum adapter_word {
    ADAPTER_TARGET,
    ADAPTER_CDB,
    ADAPTER_STATE = ADAPTER_CDB + 3,
    ADAPTER_STATUS,
    ADAPTER_RESIDUE,
    ADAPTER_SENSE,
    ADAPTER_PHASE,
    ADAPTER_ACTIVE,
    ADAPTER_LBA,
    ADAPTER_BLOCKS,
    ADAPTER_TAG,
    ADAPTER_REPLY_ERROR,
    ADAPTER_ATTENTION,
    ADAPTER_READ_ONLY,
    ADAPTER_EXTERNAL,
    ADAPTER_SECTORS,
    ADAPTER_USED_WORDS = ADAPTER_SECTORS + ADAPTER_DISKS,
    ADAPTER_WORDS = 64
};

/* The sense latch: key in bits 3:0, ASC in 15:8, ASCQ in 23:16, target in 27:24, bit 31 valid. */
#define SENSE_VALID UINT32_C(0x80000000)
enum sense_key {
    SENSE_NONE = 0,
    SENSE_NOT_READY = 2,
    SENSE_MEDIUM_ERROR = 3,
    SENSE_ILLEGAL_REQUEST = 5,
    SENSE_UNIT_ATTENTION = 6,
    SENSE_DATA_PROTECT = 7
};
enum scsi_status { SCSI_GOOD = 0x00, SCSI_CHECK_CONDITION = 0x02, SCSI_BUSY = 0x08 };

uint32_t adapter_offset(const uint8_t *state);
uint32_t adapter_read(const uint8_t *state, uint32_t word);
void adapter_write(uint8_t *state, uint32_t word, uint32_t value);
bool adapter_present(const uint8_t *state);
/* STATE is busy or data: the adapter owns the buffer or is between blocks. */
bool adapter_engaged(const uint8_t *state);

uint64_t adapter_register_access(uint8_t *state, uint32_t address, bool write, uint32_t data);
void adapter_reset(uint8_t *state);
bool adapter_state_valid(const uint8_t *state);
void adapter_tick(uint8_t *state);

/* The command tick (adapter_command.c) and block steps (adapter_media.c). */
void adapter_command(uint8_t *state);
void adapter_block_start(uint8_t *state, uint32_t wait);
void adapter_block_end(uint8_t *state);
void adapter_finish(uint8_t *state, uint32_t status, uint32_t residue);
void adapter_check(uint8_t *state, uint32_t key, uint32_t asc, uint32_t residue);
uint32_t adapter_capacity(const uint8_t *state, uint32_t target);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
