/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

AevumDeviceStatus gfx_display_capture(AevumGfxDisplayBank *bank)
{
    if (!gfx_word_buffer(bank, sizeof(*bank))) {
        return AEVUM_DEVICE_INVALID;
    }
    AevumDeviceStatus status = gfx_idle();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (gfx_state.pane) {
        return AEVUM_GFX_REFUSED;
    }
    status = gfx_scene_owned();
    if (status != AEVUM_DEVICE_OK) {
        return status;
    }
    if (GFX_PREPARED_BANK_BUSY) {
        return AEVUM_DEVICE_BUSY;
    }
    if (!gfx_prepared_available()) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }

    bank->present_control = *AEVUM_PRESENT_CONTROL;
    bank->present_origin = *AEVUM_PRESENT_ORIGIN;
    bank->present_clip_origin = *AEVUM_PRESENT_CLIP_ORIGIN;
    bank->present_clip_size = *AEVUM_PRESENT_CLIP_SIZE;
    bank->present_key = *AEVUM_PRESENT_KEY;
    bank->glyph_control = *AEVUM_GLYPH_CONTROL;
    bank->glyph_font = *AEVUM_GLYPH_FONT;
    bank->glyph_origin = *AEVUM_GLYPH_ORIGIN;
    for (uint32_t region = 0; region < AEVUM_REGION_COUNT; region++) {
        for (uint32_t word = 0; word < 4; word++) {
            bank->regions[region][word] = *AEVUM_REGION(region, word);
        }
    }
    for (uint32_t index = 0; index < 256; index++) {
        bank->palette[index] = AEVUM_SCENE_PALETTE[index];
    }
    return AEVUM_DEVICE_OK;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
