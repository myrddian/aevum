/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "glow.h"

#include <cons32_compact.h>

/* The entry task owns sound throughout. No LIBSND samples or channels are
 * allocated on compact. Keep almost six seconds ahead of the mixer, and
 * refill only the complete blocks it has already played. */
#define RING 65536u
#define BLOCK 1024u

static const uint32_t *pcm;
static uint32_t length, origin, played, written;

static Cons32DeviceStatus refill(void)
{
    while (written + BLOCK <= played + RING && origin + written < length) {
        uint32_t at = origin + written;
        uint32_t count = length - at < BLOCK ? length - at : BLOCK;
        *CONS32_SOUND_SRAM_ADDR = written % RING;
        if (__builtin_outw(CONS32_SOUND_SRAM_DATA, pcm + at / 4u, (count + 3u) / 4u)) {
            return CONS32_DEVICE_REFUSED;
        }
        written += BLOCK;
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus stream_start(const uint32_t *data, uint32_t bytes, uint32_t offset)
{
    if ((offset & 3u) || offset >= bytes) {
        return CONS32_DEVICE_INVALID;
    }
    *CONS32_COMPACT_CONTROL(0) = 0;
    pcm = data;
    length = bytes;
    origin = offset;
    played = 0;
    written = 0;
    TRY(refill());
    *CONS32_COMPACT_START(0) = 0;
    *CONS32_COMPACT_END(0) = RING - 1u;
    *CONS32_COMPACT_CURRENT(0) = 0;
    *CONS32_COMPACT_RATE(0) = 16384u; /* 11,025 Hz at 44,100 Hz */
    *CONS32_COMPACT_VOLUME(0) = 255;
    *CONS32_COMPACT_PAN(0) = 128;
    *CONS32_COMPACT_CONTROL(0) = CONS32_CHANNEL_PLAY | CONS32_COMPACT_LOOP;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus stream_position(uint32_t *position)
{
    uint32_t cursor = *CONS32_CHANNEL_POSITION(0);
    played += (cursor - played) % RING;
    *position = origin + played;
    return refill();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
