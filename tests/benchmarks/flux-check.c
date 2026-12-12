/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../integration/kernel/libgfx/checkpoint.h"
#include "flux.h"

/* The same backends as the interactive demos, with a mailbox barrier at
 * every publication. Keep checkpoint waits out of the timed run. */
int32_t main(void)
{
    uint32_t fence;
    if (flux_start(false) != CONS32_DEVICE_OK) {
        return 1;
    }
    for (uint32_t n = 1; n <= FLUX_TURN; n++) {
        if (flux_submit(n, &fence) != CONS32_DEVICE_OK ||
            flux_wait(fence, true) != CONS32_DEVICE_OK) {
            return 1;
        }
        gfx_checkpoint(n);
    }
    gfx_checkpoints_end();
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
