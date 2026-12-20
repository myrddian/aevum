/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* Read-only system words that the graphics libraries test before they open a session (ADR
 * 0076): the interrupt controller's ENABLE, for the sources the kernel serves, and
 * SYSTEM_FEATURES. Any task may read them; a store ends the program. */

static bool system_load(PProcess *process, uint32_t va, uint32_t *value)
{
    (void)process;
    return __builtin_mmio_read32((volatile uint32_t *)va, value) == 0;
}

static bool system_store(PProcess *process, uint32_t va, uint32_t value)
{
    (void)process;
    (void)va;
    (void)value;
    return false;
}

const PDriver protected_system_drivers[] = {
    { 0xF005A004u, 4u, &system_load, &system_store }, /* IRQ_ENABLE */
    { 0xF005D000u, 4u, &system_load, &system_store }, /* RAM_SIZE for libc */
    { 0xF005E018u, 4u, &system_load, &system_store }, /* SYSTEM_FEATURES */
};

const uint32_t protected_system_driver_count = sizeof protected_system_drivers / sizeof protected_system_drivers[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
