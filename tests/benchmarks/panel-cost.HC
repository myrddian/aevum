/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <aevum_gfx.h>
#include <kernel.h>

/* Read the static panel's only presentation, leaving the interactive demo unchanged. */
static I32 sample_panel(U32 *fence)
{
    AevumGfxFrame frame;
    I32 status = gfx_present(fence);
    if (status == AEVUM_DEVICE_OK && gfx_frame_status(&frame) == AEVUM_DEVICE_OK) {
        Print("gb panel %u\n", frame.cost);
        Print("gb end 0\n");
    }
    return status;
}

#define gfx_present sample_panel
#include "../../examples/graphics/guest/panel.HC"

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
