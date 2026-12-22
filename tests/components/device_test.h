/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_DEVICE_TEST_H
#define AEVUM_DEVICE_TEST_H

#include "aevum_devices.h"

#define DISK UINT32_C(0xf0054000)
#define FAILURE (AEVUM_BUS_READY | AEVUM_BUS_ERROR)

static inline uint64_t read_word(uint8_t *state, uint32_t address)
{
    return aevum_devices_bus(state, AEVUM_BUS_READ, address, 0, 15);
}

static inline uint64_t write_word(uint8_t *state, uint32_t address, uint32_t value)
{
    return aevum_devices_bus(state, AEVUM_BUS_WRITE, address, value, 15);
}

static inline void tick(uint8_t *state, uint32_t clocks)
{
    for (uint32_t i = 0; i < clocks; i++) {
        aevum_devices_tick(state);
    }
}

void test_disk(uint8_t *state);
void test_disk_last_sector(uint8_t *state);
void test_disk_sectors(uint8_t *state);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
