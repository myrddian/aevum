/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// expect: 0xFF
#include <aevum.h>

I32 main()
{
    *AEVUM_VOICE_FREQ(0) = 0x100000;
    *AEVUM_VOICE_ATTACK_DECAY(0) = 0;
    *AEVUM_VOICE_SUSTAIN_RELEASE(0) = 0xf0;
    *AEVUM_VOICE_VOLUME(0) = 255;
    *AEVUM_VOICE_CONTROL(0) = AEVUM_VOICE_SAW | AEVUM_VOICE_GATE;
    *AEVUM_TIMER_PERIOD(0) = 109000;
    while (*AEVUM_TIMER_EXPIRED(0) == 0) {
    }
    return *AEVUM_VOICE_ENV(0);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
