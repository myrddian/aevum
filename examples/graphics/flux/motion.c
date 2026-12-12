/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "flux.h"

FluxTables flux_tables;

/* FLUX.DAT holds the tables, the planet texture, then the contiguous tunnel
 * payload (wall texture, angles and depths). Read only the selected payload. */
Cons32DeviceStatus flux_start(bool tunnel)
{
    if (FileRead(FLUX_ART, (uint8_t *)&flux_tables, sizeof(flux_tables)) !=
        sizeof(flux_tables) + FLUX_TEXTURE + FLUX_TUNNEL_BYTES) {
        return CONS32_DEVICE_IO;
    }
    return flux_open(tunnel);
}

/* One turn per 512 frames, breathing twice per turn. The reference is the top
 * left of the viewport after rotating about the centre of the texture. */
void flux_matrix(uint32_t n, int32_t *m)
{
    uint32_t theta = 2u * n;
    int32_t zoom = 464 - flux_tables.sine[(4u * n + 256u) & 1023u] / 128;
    int32_t a = flux_tables.sine[(theta + 256u) & 1023u] * zoom / 256;
    int32_t b = flux_tables.sine[theta & 1023u] * zoom / 256;
    m[0] = a;
    m[1] = -b;
    m[2] = b;
    m[3] = a;
    m[4] = (128 << 16) - 320 * a + 240 * b;
    m[5] = (128 << 16) - 320 * b - 240 * a;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
