/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "glow.h"

#include <aevum_compact.h>

/* The entry task owns sound throughout. No LIBSND samples or channels are
 * allocated on compact. Keep almost six seconds ahead of the mixer, and
 * refill only the complete blocks it has already played. */
#define RING 65536u
#define BLOCK 1024u

static const uint32_t *pcm;
static uint32_t length, origin, played, written;

static AevumDeviceStatus refill(void)
{
    while (written + BLOCK <= played + RING && origin + written < length) {
        uint32_t at = origin + written;
        uint32_t count = length - at < BLOCK ? length - at : BLOCK;
        *AEVUM_SOUND_SRAM_ADDR = written % RING;
        if (__builtin_outw(AEVUM_SOUND_SRAM_DATA, pcm + at / 4u, (count + 3u) / 4u)) {
            return AEVUM_DEVICE_REFUSED;
        }
        written += BLOCK;
    }
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus stream_start(const uint32_t *data, uint32_t bytes, uint32_t offset)
{
    if ((offset & 3u) || offset >= bytes) {
        return AEVUM_DEVICE_INVALID;
    }
    *AEVUM_COMPACT_CONTROL(0) = 0;
    pcm = data;
    length = bytes;
    origin = offset;
    played = 0;
    written = 0;
    TRY(refill());
    *AEVUM_COMPACT_START(0) = 0;
    *AEVUM_COMPACT_END(0) = RING - 1u;
    *AEVUM_COMPACT_CURRENT(0) = 0;
    *AEVUM_COMPACT_RATE(0) = 16384u; /* 11,025 Hz at 44,100 Hz */
    *AEVUM_COMPACT_VOLUME(0) = 255;
    *AEVUM_COMPACT_PAN(0) = 128;
    *AEVUM_COMPACT_CONTROL(0) = AEVUM_CHANNEL_PLAY | AEVUM_COMPACT_LOOP;
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus stream_position(uint32_t *position)
{
    uint32_t cursor = *AEVUM_CHANNEL_POSITION(0);
    played += (cursor - played) % RING;
    *position = origin + played;
    return refill();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
