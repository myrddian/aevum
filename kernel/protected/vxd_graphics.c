/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../gfx_device.h"
#include "../seq_internal.h"

#include <cons32_gfx2.h>

/* The graphics trapped-device driver (ADR 0076): single-word loads and stores to the graphics
 * register page, the palette, the Copper banks and the slot and list windows, performed for the
 * task that holds the graphics claim. Once the claim is gone a store is dropped and a load reads
 * zero, and the program finds the loss at its next doorbell, as it would a device LOST; the
 * doorbells stay kernel calls (services_graphics.c). A store the kernel keeps for itself ends
 * the program: COMMIT and the upload's DEST, LENGTH and OPEN, which only GraphicsCommit and
 * GraphicsUploadOpen may write once the page tracker of ADR 0070 has checked them, and the
 * emulator's LOST test strobe. Slot words are checked by that tracker at the commit, as for a
 * privileged program. */

#define CONTROL_KEPT (CONS32_GFX2_STOP | CONS32_GFX2_ONCE | CONS32_GFX2_LOST_ACK)

static bool owner(const PProcess *process)
{
    return gfx_device_v2 && graphics_owned(process->task);
}

/* Whether a store of value to the register page at va is one a protected program may make. */
static bool register_store_allowed(uint32_t va, uint32_t value)
{
    switch (va) {
    case 0xF005C30Cu: /* COMMIT */
    case 0xF005C340u: /* UPLOAD_DEST */
    case 0xF005C344u: /* UPLOAD_LENGTH */
        return false;
    case 0xF005C348u: /* UPLOAD_CONTROL */
        return value == CONS32_GFX2_UPLOAD_ABORT;
    case 0xF005C304u: /* GFX_CONTROL */
        return (value & ~CONTROL_KEPT) == 0;
    default:
        return true;
    }
}

static bool graphics_load(PProcess *process, uint32_t va, uint32_t *value)
{
    if (!owner(process)) {
        *value = 0;
        return true;
    }
    return __builtin_mmio_read32((volatile uint32_t *)va, value) == 0;
}

static bool graphics_store(PProcess *process, uint32_t va, uint32_t value)
{
    if ((va & ~(PAGE_SIZE - 1u)) == 0xF005C000u && !register_store_allowed(va, value)) {
        return false;
    }
    if (!owner(process)) {
        return true; /* dropped */
    }
    return __builtin_mmio_write32((volatile uint32_t *)va, value) == 0;
}

const PDriver protected_graphics_drivers[] = {
    { 0xF0050000u, PAGE_SIZE, &graphics_load, &graphics_store },        /* palette */
    { 0xF005C000u, PAGE_SIZE, &graphics_load, &graphics_store },        /* registers */
    { 0xF0258000u, 4u * PAGE_SIZE, &graphics_load, &graphics_store },   /* Copper banks */
    { 0xF0260000u, 5u * PAGE_SIZE, &graphics_load, &graphics_store },   /* slots and list */
};

const uint32_t protected_graphics_driver_count =
    sizeof protected_graphics_drivers / sizeof protected_graphics_drivers[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
