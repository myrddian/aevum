/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See COPYING.LESSER and LICENSE for the terms governing use, modification, and redistribution.
 */

#include "internal.h"

#include <string.h>

/* The frames in flight (spec/abi/libgfx-v3-frames.md#uploads, Bitmaps a batch names): the
 * surfaces of a flushed batch, which its frame names until it is published. A result can await
 * display while a list executes and another is queued. */

typedef struct {
    uint32_t stamp, count;
    uint32_t bases[GFX2_OWNER_SURFACES];
} Flight;

static Flight flights[3];

void gfx2_flight_reset(void)
{
    memset(flights, 0, sizeof(flights));
}

/* The batch committed with `stamp` named surfaces at these VRAM addresses. */
void gfx2_flight_note(uint32_t stamp, const uint32_t *bases, uint32_t count)
{
    flights[0] = flights[1];
    flights[1] = flights[2];
    flights[2].stamp = stamp;
    flights[2].count = count;
    for (uint32_t i = 0; i < count; i++) {
        flights[2].bases[i] = bases[i];
    }
}

bool gfx2_flight_names(uint32_t base, uint32_t *stamp)
{
    bool named = false;

    for (uint32_t flight = 0; flight < 3u; flight++) {
        const Flight *f = &flights[flight];
        for (uint32_t i = 0; i < f->count; i++) {
            if (f->bases[i] == base) {
                if (!gfx2_published(f->stamp)) {
                    *stamp = f->stamp;
                    named = true;
                }
                break;
            }
        }
    }
    return named;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
