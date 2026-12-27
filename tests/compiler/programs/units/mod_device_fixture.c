/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

/* This monitor fixture has a single thread in place of the kernel's task owner. */
#include "../../../../system/libsnd/internal.h"
#include "../../../../system/libsnd/backend.c"
#include "../../../../system/libsnd/channels.c"
#include "../../../../system/libsnd/lanes.c"
#include "../../../../system/libsnd/music_channels.c"
#include "../../../../system/libsnd/samples.c"
#include "../../../../system/libsnd/sram.c"

/* The V2 machine: samples live in SDRAM behind the compact sound registers. */
SndSession snd_session = { .compact = true };

/* The monitor has no protected address space or device dispatcher. */
int32_t DriverRequest(uint32_t driver, uint32_t op, uint32_t a, uint32_t b, uint32_t c)
{
    (void)driver;
    (void)op;
    (void)a;
    (void)b;
    (void)c;
    return 0;
}

AevumDeviceStatus snd_owner(void)
{
    return AEVUM_DEVICE_OK;
}

void snd_sample_clip_reassign(void)
{
    /* The interpreter fixture never queues or takes ownership of sample clips. */
}

#if SND_SEQ_MOD
void snd_mod_quiesce(void)
{
    /* The interpreter fixture does not run the MOD transport or any list jobs. */
}
#endif

/* This fixture runs without a kernel task or a sound interrupt subscription. */
int32_t SoundWait(uint32_t mask)
{
    (void)mask;
    return AEVUM_DEVICE_FAULT_UNAVAILABLE;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
