/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../timing.h"
#include <cons32_dsp.h>

/* The drivers of trapped devices (vxd.c, spec/abi/kernel-v17.md#trapped-devices). Each owns a range of
 * device addresses and performs a word access there for a protected process, or refuses it. */

#define SOUND_PAGE 0xF005B000u

/* The sound page: PCM voices, the synth and the DSP. A process reaches it only while its task
 * holds the sound claim, which SoundAcquire takes and the task's end releases, so the claim the
 * kernel already arbitrates is the whole policy. The registers' own rules then apply, as they do
 * for a privileged program. */
static bool sound_load(PProcess *process, uint32_t va, uint32_t *value)
{
    /* DSP INFO can inspect an installed patch before snd_init. Only the
     * non-consuming metadata registers are public, never patch RAM. */
    bool info = (va >= (uint32_t)CONS32_DSP_STATUS && va <= (uint32_t)CONS32_DSP_SHAPE) ||
                (va >= (uint32_t)CONS32_DSP_COST && va <= (uint32_t)CONS32_DSP_PATCH);

    return (info || sound_owned(process->task)) && __builtin_mmio_read32((volatile uint32_t *)va, value) == 0;
}

static bool sound_store(PProcess *process, uint32_t va, uint32_t value)
{
    return sound_owned(process->task) && __builtin_mmio_write32((volatile uint32_t *)va, value) == 0;
}

const PDriver protected_drivers[] = {
    { SOUND_PAGE, PAGE_SIZE, &sound_load, &sound_store },
};

const uint32_t protected_driver_count = sizeof protected_drivers / sizeof protected_drivers[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
