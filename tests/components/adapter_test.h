/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_ADAPTER_TEST_H
#define CONS32_ADAPTER_TEST_H

/* Bus helpers for the I/O adapter of peripherals v15 (spec/devices/mmio-v15.md). */

#include "device_test.h"

#undef NDEBUG
#include <assert.h>

#define TARGET (DISK + 0x210)
#define CDB0 (DISK + 0x214)
#define ISSUE (DISK + 0x220)
#define STATE (DISK + 0x224)
#define STATUS (DISK + 0x228)
#define RESIDUE (DISK + 0x22c)
#define IRQ_PENDING_ADDRESS UINT32_C(0xf005a000)
#define IRQ_ACK_ADDRESS UINT32_C(0xf005a008)

enum { IDLE, BUSY, DONE, TIMEOUT, DATA };
enum { GOOD = 0x00, CHECK = 0x02 };

/* The reply of a strict (v5.1) access without the lanes a refused read fills. */
static inline uint64_t strict(uint8_t *state, uint32_t command, uint32_t address, uint32_t data,
                              uint32_t lanes)
{
    uint64_t reply = cons32_devices_bus_profile(state, command, address, data, lanes,
                                                CONS32_BUS_PROFILE_V5_1);
    return reply & CONS32_BUS_REFUSED ? reply & ~UINT64_C(0xffffffff) : reply;
}

static inline uint64_t refused(uint32_t kind)
{
    return CONS32_BUS_READY | CONS32_BUS_REFUSED | (uint64_t)kind << CONS32_BUS_REFUSAL_SHIFT;
}

static inline uint32_t word(uint8_t *state, uint32_t address)
{
    uint64_t reply = read_word(state, address);
    assert((reply & ~UINT64_C(0xffffffff)) == CONS32_BUS_READY);
    return (uint32_t)reply;
}

/* Writes TARGET and the three CDB words from twelve CDB bytes, then ISSUE 1. */
static inline void issue(uint8_t *state, uint32_t target, const uint8_t *cdb)
{
    assert(write_word(state, TARGET, target) == CONS32_BUS_READY);
    for (uint32_t index = 0; index < 3; index++) {
        const uint8_t *bytes = cdb + 4 * index;
        uint32_t value = bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
                         (uint32_t)bytes[3] << 24;
        assert(write_word(state, CDB0 + 4 * index, value) == CONS32_BUS_READY);
    }
    assert(write_word(state, ISSUE, 1) == CONS32_BUS_READY);
}

/* Ticks the issuing edge and the command tick, so a command that moves no block has ended. */
static inline uint32_t run_command(uint8_t *state, uint32_t target, const uint8_t *cdb)
{
    issue(state, target, cdb);
    tick(state, 1);
    assert(word(state, STATE) == BUSY);
    tick(state, 1);
    return word(state, STATE);
}

static inline uint8_t window_byte(uint8_t *state, uint32_t index)
{
    return (uint8_t)(word(state, DISK + (index & ~3u)) >> (8 * (index & 3u)));
}

void test_adapter_commands(uint8_t *state);
void test_adapter_refusals(uint8_t *state);
void test_adapter_resident(uint8_t *state);
void test_adapter_host(uint8_t *state);
void test_adapter_reset_and_validity(uint8_t *state);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
