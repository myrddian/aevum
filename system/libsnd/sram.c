/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

#if __CONS32_PROFILE__
#include <cons32.h>
#include "../include/address_limit.h"

#define OUTW_BATCH 32u

bool snd_can_output_words(const uint8_t *data, uint32_t words)
{
    uint32_t start = (uint32_t)data;
    uint32_t limit = __builtin_rdctx(2);
    uint32_t base = __builtin_rdctx(3);
    return (start & 3u) == 0 &&
           (start >= base || (start < limit && words * 4u <= limit - start));
}

static uint32_t pack(const uint8_t *data, uint32_t bytes)
{
    uint32_t word = 0;
    for (uint32_t i = 0; i < bytes; i++) {
        word |= (uint32_t)data[i] << (i * 8u);
    }
    return word;
}

/* Hold the auto-incrementing port under one interrupt mask for each short batch. */
static uint32_t write_batch(uint32_t address, const uint32_t *data, uint32_t words)
{
    uint32_t enabled = __builtin_rdctx(7);
    __builtin_di();
    uint32_t refused = __builtin_mmio_write32(CONS32_SOUND_SRAM_ADDR, address);
    uint32_t remaining = words;
    if (refused == 0) {
        remaining = __builtin_outw(CONS32_SOUND_SRAM_DATA, data, words);
    }
    if (enabled) {
        __builtin_ei();
    }
    return remaining;
}

static uint32_t write_tail(uint32_t address, const uint8_t *data, uint32_t length)
{
    uint32_t word = pack(data, length);
    uint32_t enabled = __builtin_rdctx(7);
    __builtin_di();
    uint32_t refused = __builtin_mmio_write32(CONS32_SOUND_SRAM_ADDR, address);
    if (refused == 0) {
        refused = __builtin_mmio_write32(CONS32_SOUND_SRAM_DATA, word);
    }
    if (enabled) {
        __builtin_ei();
    }
    return refused;
}

Cons32DeviceStatus snd_backend_upload(uint32_t address, const uint8_t *data, uint32_t length)
{
    uint32_t staging[OUTW_BATCH];

    /* In user mode the sound claim is exclusive. The VxD limits the
     * physical transfers and checks the source one page at a time. */
    if (program_limit() == 0xF0000000u && length >= 4u && snd_can_output_words(data, length / 4u)) {
        uint32_t words = length / 4u;

        if (__builtin_mmio_write32(CONS32_SOUND_SRAM_ADDR, address) ||
            __builtin_outw(CONS32_SOUND_SRAM_DATA, (const uint32_t *)data, words)) {
            return CONS32_DEVICE_REFUSED;
        }
        address += words * 4u;
        data += words * 4u;
        length -= words * 4u;
    }
    while (length >= 4u) {
        uint32_t words = length / 4u;
        if (words > OUTW_BATCH) {
            words = OUTW_BATCH;
        }
        const uint32_t *batch = (const uint32_t *)data;
        if (!snd_can_output_words(data, words)) {
            for (uint32_t i = 0; i < words; i++) {
                staging[i] = pack(data + i * 4u, 4u);
            }
            batch = staging;
        }
        uint32_t remaining = write_batch(address, batch, words);
        if (remaining != 0) {
            return CONS32_DEVICE_REFUSED;
        }
        uint32_t bytes = words * 4u;
        address += bytes;
        data += bytes;
        length -= bytes;
    }
    if (length != 0 && write_tail(address, data, length) != 0) {
        return CONS32_DEVICE_REFUSED;
    }
    return CONS32_DEVICE_OK;
}
#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
