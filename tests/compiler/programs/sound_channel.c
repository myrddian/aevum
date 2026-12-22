/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// expect: 0x2001
#include <aevum.h>

int main(void)
{
    *AEVUM_SOUND_SRAM_ADDR = 0;
    for (uint32_t point = 1; point <= 32; point += 4) {
        *AEVUM_SOUND_SRAM_DATA = point | (point + 1) << 8 | (point + 2) << 16 |
                                  (point + 3) << 24;
    }

    *AEVUM_CHANNEL_START(0) = 0;
    *AEVUM_CHANNEL_LENGTH(0) = 32;
    *AEVUM_CHANNEL_RATE(0) = 0x10000;
    *AEVUM_CHANNEL_VOLUME(0) = 255;
    *AEVUM_CHANNEL_CONTROL(0) = AEVUM_CHANNEL_PLAY | AEVUM_CHANNEL_IRQ;
    while ((*AEVUM_IRQ_PENDING & AEVUM_IRQ_SOUND) == 0) {
    }
    return (*AEVUM_CHANNEL_POSITION(0) << 8) | *AEVUM_SOUND_STATUS;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
