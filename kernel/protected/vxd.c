/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* Trapped devices (spec/abi/kernel-v17.md, ADR 0069): virtual device drivers in the style of
 * trap-and-emulate port drivers. No device page is ever mapped for a user, so a protected
 * program's load or store at a device address leaves user mode as an absent data access, with
 * the operands as they were before the instruction and the frame PC on it. When a driver owns
 * that address, the task's service of the exit emulates it: the instruction at PC is
 * decoded through the process's tables, the driver performs or refuses the access on the real
 * device, and the frame resumes at NPC with the operands the instruction would have left. An
 * access no driver owns, a refused one and any other instruction at a device address end the
 * task as an unrepaired fault does. A trapped access never reaches the bus, so the driver
 * performs it exactly once. */

static const PDriver *find_driver(const PDriver *drivers, uint32_t count, uint32_t va)
{
    uint32_t i;

    for (i = 0; i < count; i++) {
        if (va >= drivers[i].base && va - drivers[i].base < drivers[i].bytes) {
            return &drivers[i];
        }
    }
    return NULL;
}

/* The driver that owns va, or NULL: sound (vxd_sound.c), graphics and system. */
const PDriver *protected_driver_of(uint32_t va)
{
    const PDriver *driver = find_driver(protected_drivers, protected_driver_count, va);

    if (driver == NULL) {
        driver = find_driver(protected_graphics_drivers, protected_graphics_driver_count, va);
    }
    if (driver == NULL) {
        driver = find_driver(protected_system_drivers, protected_system_driver_count, va);
    }
    return driver;
}

/* The opcode byte at the frame PC, read through the process's tables, or 0 when the PC is not
 * on an executable user page. Opcode 0 is no memory access. */
static uint32_t opcode_at(const PProcess *process)
{
    uint32_t code = protected_translate(process, process->frame[PFRAME_PC], PTE_V | PTE_U | PTE_X);

    return code != 0 ? *(const uint8_t *)code : 0u;
}

/* The decoder of each operation owns the frame edits on success. */
bool protected_device(PProcess *process)
{
    uint32_t va = process->frame[PFRAME_FAULT_ADDRESS];
    uint32_t opcode;

    if ((process->status & ~MMU_STATUS_WRITE) != (MMU_STATUS_USER | MMU_KIND_ABSENT) ||
        protected_driver_of(va) == NULL) {
        return false;
    }
    opcode = opcode_at(process);
    if (!protected_scalar(process, opcode) && !protected_block(process, opcode) &&
        !protected_rectangle(process, opcode)) {
        return false;
    }
    protected_stats.devices++;
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
