/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "seq_internal.h"
#include "machine_profile.h"

#if __CONS32_PROFILE__
/* The register seam of the sequencer (ADR 0075). The full machine's four channels have every
 * register of the job protocol. The compact machine's two DMA banks have the list, control,
 * status, event and progress registers at the same offsets, and none of the rest: this file
 * keeps GENERATION, AUTHORITY, DATA and SCRATCH for them, reads the stream registers as zero and
 * admits each list in software before it starts it (seq_admit.c). */

#define COMPACT_CHANNELS 2u

static uint32_t shadow[COMPACT_CHANNELS][SQ_SYSTEM_TARGET + 1];

/* Registers a compact bank implements, by index: LIST, COUNT, DESC, DESC_COUNT, CONTROL,
 * STATUS, EVENTS, ACK, PC, PROGRESS and ERROR_ADDRESS. */
static bool in_bank(uint32_t reg)
{
    return reg <= SQ_DESC_COUNT || reg == SQ_CONTROL || reg == SQ_STATUS ||
           (reg >= SQ_EVENTS && reg <= SQ_ERROR_ADDRESS);
}

uint32_t seq_channel_count(void)
{
    return machine_compact ? COMPACT_CHANNELS : SEQ_CHANNELS;
}

uint32_t seq_channel_of(const SeqJob *job)
{
    return (uint32_t)(job - seq_jobs);
}

uint32_t seq_bank_read(uint32_t channel, uint32_t reg)
{
    if (!machine_compact) {
        return SEQ_BANK(channel)[reg];
    }
    if (channel >= COMPACT_CHANNELS) {
        return 0;
    }
    return in_bank(reg) && reg != SQ_CONTROL ? SEQ_BANK(channel)[reg] : shadow[channel][reg];
}

/* Starts a compact bank's list once it is idle and admitted, and advances its generation. */
static uint32_t compact_start(uint32_t channel)
{
    uint32_t refused;

    if (!seq_terminal(SEQ_BANK(channel)[SQ_STATUS] & 0xffu)) {
        return SEQ_REFUSED_BUSY;
    }
    if (!seq_compact_admitted(shadow[channel])) {
        return SEQ_REFUSED_INVALID;
    }
    refused = __builtin_mmio_write32(SEQ_BANK(channel) + SQ_CONTROL, SQ_START);
    if (refused == 0) {
        shadow[channel][SQ_GENERATION] = shadow[channel][SQ_GENERATION] + 1u == 0
            ? 1u : shadow[channel][SQ_GENERATION] + 1u;
    }
    return refused;
}

/* Writes value to a channel register and returns the device's refusal, or zero. */
uint32_t seq_bank_store(uint32_t channel, uint32_t reg, uint32_t value)
{
    if (!machine_compact) {
        return __builtin_mmio_write32(SEQ_BANK(channel) + reg, value);
    }
    if (channel >= COMPACT_CHANNELS) {
        return SEQ_REFUSED_INVALID;
    }
    if (reg == SQ_CONTROL) {
        if (value == SQ_START) {
            return compact_start(channel);
        }
        return value == SQ_STOP ? __builtin_mmio_write32(SEQ_BANK(channel) + SQ_CONTROL, value)
                                : SEQ_REFUSED_INVALID; /* FINISH and system copies */
    }
    if (reg == SQ_GENERATION || reg == SQ_HEAD || reg == SQ_TAIL || reg == SQ_CAPACITY) {
        return SEQ_REFUSED_INVALID;
    }
    shadow[channel][reg] = value;
    return in_bank(reg) ? __builtin_mmio_write32(SEQ_BANK(channel) + reg, value) : 0;
}

void seq_bank_write(uint32_t channel, uint32_t reg, uint32_t value)
{
    (void)seq_bank_store(channel, reg, value);
}
#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
