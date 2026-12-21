/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../seq_internal.h"
#include "../machine_profile.h"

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

/* The binary mailbox belongs to the graphics checkpoint protocol.
 * Reads can consume a reply, so only the display owner may use it. */
static bool mailbox_load(PProcess *process, uint32_t va, uint32_t *value)
{
    return va != (uint32_t)CONS32_MAILBOX_SEND && graphics_owned(process->task) &&
           system_load(process, va, value);
}

static bool mailbox_store(PProcess *process, uint32_t va, uint32_t value)
{
    return va == (uint32_t)CONS32_MAILBOX_SEND && graphics_owned(process->task) &&
           __builtin_mmio_write32(CONS32_MAILBOX_SEND, value) == 0;
}

/* The emulator has writable glyph storage. The hardware font is ROM. */
static bool font_store(PProcess *process, uint32_t va, uint32_t value)
{
    return !machine_compact && graphics_owned(process->task) &&
           __builtin_mmio_write32((volatile uint32_t *)va, value) == 0;
}

const PDriver protected_system_drivers[] = {
    { 0xF0055000u, 12u, &mailbox_load, &mailbox_store },
    { 0xF0057000u, 4800u, &system_load, &system_store }, /* read-only text cells, like ConCells */
    { 0xF0059000u, PAGE_SIZE, &system_load, &font_store }, /* font window */
    { 0xF005A000u, 4u, &system_load, &system_store }, /* read-only IRQ_PENDING */
    { 0xF005A004u, 4u, &system_load, &system_store }, /* IRQ_ENABLE */
    { 0xF005D000u, 4u, &system_load, &system_store }, /* RAM_SIZE for libc */
    { 0xF005E018u, 4u, &system_load, &system_store }, /* SYSTEM_FEATURES */
};

const uint32_t protected_system_driver_count = sizeof protected_system_drivers / sizeof protected_system_drivers[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
