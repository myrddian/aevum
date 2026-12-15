/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

#include <cons32_compact.h>

/* Like gfx_driver_detect, check for the CPU control aperture before
 * SYSTEM_FEATURES, then the graphics device before its status port. */
bool gfx2_target_allowed(void)
{
    return (*CONS32_IRQ_ENABLE & (1u << 8)) &&
           CONS32_COMPACT_PROFILE(*CONS32_SYSTEM_FEATURES);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
