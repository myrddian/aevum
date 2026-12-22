/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_SOFTWARE_FONT_H
#define AEVUM_SOFTWARE_FONT_H

#include <aevum_compact.h>
#include "../../build/font8x16.h"

/* Compact's boot font is private to the console. Use the same generated
 * 256 x 16 rows in guest memory. On older machines retain a live pointer
 * so that character edits and font reloads still see writable Font RAM. */
static const volatile uint8_t *software_font(void)
{
    static const volatile uint8_t *source;
    if (!source) {
        source = AEVUM_FONT_RAM;
        if ((*AEVUM_IRQ_ENABLE & (1u << 8)) && AEVUM_COMPACT_PROFILE(*AEVUM_SYSTEM_FEATURES)) {
            source = aevum_boot_font;
        }
    }
    return source;
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
