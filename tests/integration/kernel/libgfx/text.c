/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "probe.h"

/* Raster text (spec/abi/libgfx-v2.md#raster-text) in a BUFFERED_1024 session: opaque and
 * transparent strings, an XOR string as wide as the page over a filled background, glyphs that
 * the clip and the page's left edge cut inside their bytes, and the step form run to its end and
 * cancelled. V2 draws the kernel's font. */

static int32_t strings(void)
{
    static const uint8_t word[3] = {'A', 'g', '#'}, bars[2] = {'E', 'H'};
    static uint8_t wide[128];

    OK(gfx_text(100, 100, word, 3, 5, 6));
    OK(gfx_fill(100, 120, 24, 16, 7));
    OK(gfx_text(100, 120, word, 3, 9, AEVUM_GFX_TRANSPARENT));

    for (uint32_t i = 0; i < sizeof(wide); ++i) {
        wide[i] = (uint8_t)('0' + i % 10u);
    }
    OK(gfx_fill(0, 220, 1024, 16, 0x33));
    OK(gfx_blit_mode(AEVUM_GFX_XOR));
    OK(gfx_text(0, 220, wide, sizeof(wide), 0x0F, 0x50));
    OK(gfx_blit_mode(AEVUM_GFX_REPLACE));

    OK(gfx_fill(200, 160, 16, 16, 7));
    OK(gfx_clip(203, 160, 100, 16));
    OK(gfx_text(200, 160, bars, 2, 5, 6));
    OK(gfx_clip(0, 0, 1024, 768));
    OK(gfx_text(-3, 180, bars, 2, 5, 6));
    return 0;
}

static int32_t steps(void)
{
    static const uint8_t word[2] = {'E', 'g'};
    AevumGfxProgress next;
    AevumDeviceStatus status;

    OK(gfx_fill(300, 200, 40, 16, 7));
    CHECK(gfx_text_begin(300, 200, 2, 5, 6) == AEVUM_DEVICE_PENDING);
    do {
        CHECK(gfx_progress(&next) == AEVUM_DEVICE_PENDING);
        if (next.wait == AEVUM_GFX_WAIT_FRAME) {
            WaitFrame(); /* the batch waits for the earlier frame to start */
        }
        status = gfx_step(word + next.offset, next.length, 0);
    } while (status == AEVUM_DEVICE_PENDING);
    CHECK(status == AEVUM_DEVICE_OK);

    /* The driver records a string with its last glyph, so a cancel before it draws nothing. */
    CHECK(gfx_text_begin(320, 200, 2, 5, 6) == AEVUM_DEVICE_PENDING);
    CHECK(gfx_step(word, 1, 0) == AEVUM_DEVICE_PENDING);
    OK(gfx_cancel());
    return 0;
}

int32_t probe_text(void)
{
    if (!probe_selected("text")) {
        return 0;
    }
    OK(gfx_open(AEVUM_GFX_BUFFERED_1024, 0));
    OK(gfx_font_reload());
    OK(gfx_fill(0, 0, 1024, 768, 0));
    int32_t result = strings();
    if (result == 0) {
        result = steps();
    }
    if (result == 0) {
        result = probe_show("text");
    }
    if (result == 0) {
        OK(gfx_close());
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
