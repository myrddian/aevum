/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef CONS32_ADDRESS_LIMIT_H
#define CONS32_ADDRESS_LIMIT_H

#include <cons32.h>
#ifdef __CONS32__
#include <kernel.h>
#endif

/* G2 and the drawing libraries used the machine size as a coarse range
 * check. In user mode the MMU checks actual mappings and permissions.
 * Cache the boundary per program, including across claim changes. */
#ifdef __CONS32__
static uint32_t address_limit;

static uint32_t resolve_limit(void)
{
    address_limit = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PROBE, 0, 0, 0) == 1 ?
                    0xF0000000u : *CONS32_RAM_SIZE;
    return address_limit;
}

/* A hit must fit inside the privileged driver's commit-to-open window. */
#define program_limit() (address_limit ? address_limit : resolve_limit())
/* ABI v19. Each thread sees its own immutable task ID at this VA. */
#define program_task_id() (program_limit() == 0xF0000000u ? *(const volatile int32_t *)0x00310000u : TaskId())
#else
#define program_limit() (*CONS32_RAM_SIZE)
#define program_task_id() TaskId()
#endif

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
