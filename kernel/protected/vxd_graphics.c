/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../gfx_device.h"
#include "../seq_internal.h"

#include <aevum_gfx2.h>

/* The graphics trapped-device driver (ADR 0076): single-word loads and stores to the graphics
 * register page, the palette, the Copper banks and the slot and list windows, performed for the
 * task that holds the graphics claim, and stores to the upload window and the glyph map. Block
 * moves into these pages are finished by vxd_block.c through the same functions. Once the claim
 * is gone a store is dropped and a load reads zero, and the program finds the loss at its next
 * doorbell, as it would a device LOST; the doorbells stay kernel calls (services_graphics.c).
 * A store the kernel keeps for itself ends the program: COMMIT and the upload's DEST, LENGTH and
 * OPEN, which only GraphicsCommit and GraphicsUploadOpen may write once the page tracker of ADR
 * 0070 has checked them, and GFX_CONTROL bits other than STOP, ONCE and LOST_ACK. Slot words
 * are checked by that tracker at the commit, as for a privileged program. */

#define CONTROL_KEPT (AEVUM_GFX2_STOP | AEVUM_GFX2_ONCE | AEVUM_GFX2_LOST_ACK)

static bool owner(const PProcess *process)
{
    return graphics_owned(process->task);
}

/* A V1 lease covers tile, map, sprite, palette, scene Copper and
 * submit state only. The display and raster stay with the lender. */
static bool legacy_scene(uint32_t va)
{
    if (gfx_device_v2 || SceneLessee() != TaskId()) {
        return false;
    }
    return (va >= 0xF0200000u && va < 0xF0252400u) ||
           (va >= 0xF0254000u && va < 0xF0258000u) ||
           (va >= 0xF005C000u && va <= 0xF005C00Cu) ||
           (va >= 0xF005C014u && va <= 0xF005C024u) ||
           (va >= 0xF005C040u && va < 0xF005C080u) ||
           va == 0xF005C094u || va == 0xF005C098u;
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
        return value == AEVUM_GFX2_UPLOAD_ABORT;
    case 0xF005C304u: /* GFX_CONTROL */
        return (value & ~CONTROL_KEPT) == 0;
    default:
        return true;
    }
}

static bool graphics_load(PProcess *process, uint32_t va, uint32_t *value)
{
    if (!owner(process) && !legacy_scene(va)) {
        /* A pane uses PaletteSet for the non-system entries. */
        if ((va >= 0xF0050040u && va < 0xF0050400u) ||
            (!gfx_device_v2 && va == 0xF005C010u && SceneLessee() == TaskId())) {
            return __builtin_mmio_read32((volatile uint32_t *)va, value) == 0;
        }
        /* Frame counters stay readable during an epoch transition. */
        if (va == 0xF005C008u || (gfx_device_v2 && va == (uint32_t)AEVUM_GFX2_FRAME_PUBLISHED)) {
            return __builtin_mmio_read32((volatile uint32_t *)va, value) == 0;
        }
        /* LIBG2 must be able to select the right register set before
         * GraphicsAcquire. Only expose static capabilities. */
        *value = 0;
        if (gfx_device_v2 && va == (uint32_t)AEVUM_GFX2_STATUS) {
            *value = *AEVUM_GFX2_STATUS & AEVUM_GFX2_INLINE_CP;
        }
        if (gfx_device_v2 && va == (uint32_t)AEVUM_GFX2_PP_CAPS) {
            *value = *AEVUM_GFX2_PP_CAPS;
        }
        return true;
    }
    return __builtin_mmio_read32((volatile uint32_t *)va, value) == 0;
}

/* The upload window is write-only: a read is the device's Direction error. */
static bool window_load(PProcess *process, uint32_t va, uint32_t *value)
{
    (void)process;
    (void)va;
    (void)value;
    return false;
}

static bool graphics_store(PProcess *process, uint32_t va, uint32_t value)
{
    if ((va & ~(PAGE_SIZE - 1u)) == 0xF005C000u && !register_store_allowed(va, value)) {
        return false;
    }
    if (!owner(process) && !legacy_scene(va)) {
        return true; /* dropped */
    }
    if (__builtin_mmio_write32((volatile uint32_t *)va, value) == 0) {
        return true;
    }
    /* V1 refuses SUBMIT while it renders or the Blitter runs, which another task can start at any time.
     * That changes nothing, and LIBGFX reads the refusal from STATUS and tries again. */
    return !gfx_device_v2 && va == (uint32_t)AEVUM_VIDEO_SUBMIT;
}

/* Historical emulator graphics memory. The scratch window overlaps the
 * V2 list and upload windows. Select the driver before resolving them. */
static const PDriver legacy[] = {
    { 0xF0000000u, 0x4B000u, &graphics_load, &graphics_store },
    { 0xF0100000u, 0xC0000u, &graphics_load, &graphics_store },
    { 0xF0200000u, 0x52400u, &graphics_load, &graphics_store },
    { 0xF0254000u, 0x4000u, &graphics_load, &graphics_store },
    { 0xF0260000u, 0x40000u, &graphics_load, &graphics_store },
};

const PDriver *protected_legacy(uint32_t va)
{
    if (!gfx_device_v2) {
        for (uint32_t i = 0; i < sizeof legacy / sizeof legacy[0]; i++) {
            if (va >= legacy[i].base && va - legacy[i].base < legacy[i].bytes) {
                return &legacy[i];
            }
        }
    }
    return NULL;
}

const PDriver protected_graphics_drivers[] = {
    { 0xF0050000u, PAGE_SIZE, &graphics_load, &graphics_store },        /* palette */
    { 0xF0056000u, 12u, &graphics_load, &graphics_store },              /* mode and cursor */
    { 0xF005C000u, PAGE_SIZE, &graphics_load, &graphics_store },        /* registers */
    { 0xF0252000u, 1024u, &graphics_load, &graphics_store },             /* scene palette */
    { 0xF0254000u, 8u * PAGE_SIZE, &graphics_load, &graphics_store },    /* Copper banks */
    { 0xF0260000u, 5u * PAGE_SIZE, &graphics_load, &graphics_store },   /* slots and list */
    { 0xF0270000u, 16u * PAGE_SIZE, &window_load, &graphics_store },    /* upload window */
    { 0xF02B0000u, 8u * PAGE_SIZE, &graphics_load, &graphics_store },   /* glyph bitmap */
    { 0xF02A0000u, 12u * PAGE_SIZE, &graphics_load, &graphics_store },  /* glyph map */
};

const uint32_t protected_graphics_driver_count =
    sizeof protected_graphics_drivers / sizeof protected_graphics_drivers[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
