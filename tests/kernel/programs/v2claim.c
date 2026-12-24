/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <kernel.h>
#include <stddef.h>
#include <stdint.h>

#include "aevum.h"

/* V2CLAIM, for tests/integration/kernel/graphics_claim_v2.sh: the kernel's graphics
 * claim on a Graphics V2 machine (peripherals v14), without a LIBGFX session. Each claim writes
 * GFX_CONTROL 2, ONCE with STOP clear, so a later reading of 1 shows that a GRAPHICS_RELEASE ran
 * (§Stopping). The program takes the claim and exits, and its end releases the screen. With
 * "lend" it first asks to lend the screen, which V2 refuses. Each step prints one line.
 */

#define GFX_CONTROL ((__device uint32_t *)0xF005C304u)
#define GFX_ONCE 2u

int main(int argc, char **argv)
{
    int32_t claimed = GraphicsAcquire();

    *GFX_CONTROL = GFX_ONCE;
    aevum_print("V2CLAIM claim %d control %u\n", claimed, *GFX_CONTROL);
    if (argc > 1 && argv[1][0] == 'l') {
        aevum_print("V2CLAIM lend %d\n", GraphicsLend(1));
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
