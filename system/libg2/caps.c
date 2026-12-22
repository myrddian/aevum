/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

#include <string.h>

/* g2_caps (spec/abi/libg2-v1.md#sessions): the machine's four memory sizes and the session. It
 * makes no epoch test, so it works in every state of an open session, lent or lost. */
AevumDeviceStatus g2_caps(AevumG2Caps *out)
{
    if (!g2_state.open || g2_state.owner != TaskId() || !g2_word_buffer(out, sizeof(*out))) {
        return AEVUM_DEVICE_INVALID;
    }
    uint32_t vram = *AEVUM_GFX2_VRAM_SIZE;

    memset(out, 0, sizeof(*out));
    out->version = AEVUM_G2_VERSION;
    out->tram_input = *AEVUM_GFX2_TRAM_INPUT_SIZE;
    out->tram_map = *AEVUM_GFX2_TRAM_MAP_SIZE;
    out->tram_output = *AEVUM_GFX2_TRAM_OUTPUT_SIZE;
    out->vram = vram;
    out->asset_free = g2_assets_free();
    out->pass_transfers = G2_PASS_TRANSFERS;
    out->epoch = g2_state.epoch;
    return AEVUM_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
