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

#define OP_LOAD 0x0Cu
#define OP_STORE 0x0Du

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

/* Emulates process's last exit and returns true when it was a word load or store that a driver
 * owns and allows, leaving the frame to resume at NPC. Returns false, changing nothing, for every
 * other exit. Called in the task's service of its exit (exit.c), so a driver may take the lock. */
bool protected_device(PProcess *process)
{
    uint32_t *frame = process->frame;
    uint32_t va = frame[PFRAME_FAULT_ADDRESS];
    uint32_t count = frame[PFRAME_COUNT];
    uint32_t *tos = &frame[PFRAME_OPERANDS + count - 1u];
    const PDriver *driver = protected_driver_of(va);
    uint32_t opcode;
    uint32_t value;

    if ((process->status & ~MMU_STATUS_WRITE) != (MMU_STATUS_USER | MMU_KIND_ABSENT) || driver == NULL) {
        return false;
    }
    opcode = opcode_at(process);
    if (opcode == OP_LOAD && count >= 1u && *tos == va) {
        if (!driver->load(process, va, &value)) {
            return false;
        }
        *tos = value;
    } else if (opcode == OP_STORE && count >= 2u && *tos == va) {
        if (!driver->store(process, va, tos[-1])) {
            return false;
        }
        frame[PFRAME_COUNT] = count - 2u;
    } else if (protected_block(process, opcode)) {
        protected_stats.devices++;
        return true; /* the block has set PC itself */
    } else {
        return false; /* a narrow access, a byte block or OUTW: not emulated */
    }
    frame[PFRAME_PC] = frame[PFRAME_NPC];
    protected_stats.devices++;
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
