/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "timing.h"
#include "machine_profile.h"
#include <cons32_compact.h>
#include <cons32_dsp.h>

/* The owner holds a cooperative claim until task_release. MMIO remains available to standalone
 * programs. The kernel keeps no pointers to guest code and runs the cleanup with the lock held. */
static Task *owner;
static uint32_t dsp_id;
#if __CONS32_PROFILE__
static __shared bool cleanup;
#endif

uint32_t SoundDspVersion(void)
{
    return dsp_id;
}

#if __CONS32_PROFILE__
/* Upper bits are ignored by build 51. Both writes leave every W1C bit clear.
 * Only a matching signature makes the otherwise unmapped ID address safe. */
void sound_probe(void)
{
    uint32_t reply;

    if (!machine_compact ||
        __builtin_mmio_write32(CONS32_COMPACT_RAMP_STATUS, 0x44535000u) ||
        __builtin_mmio_write32(CONS32_COMPACT_RAMP_STATUS, 0xba5e1000u) ||
        __builtin_mmio_read32(CONS32_COMPACT_RAMP_STATUS, &reply) ||
        (reply & 0xfffff000u) != 0x44531000u) {
        return;
    }
    if (!__builtin_mmio_read32(CONS32_DSP_ID, &reply) &&
        (reply == 0x44535001u || reply == 0x44535002u)) {
        dsp_id = reply;
    }
}

/* Reserve the claim during restoration. No interrupt lock spans a sample wait.
 * A kill during this call goes through sound_task_end and rearms QUIET. */
static int32_t finish_cleanup(void)
{
    uint32_t state = *CONS32_DSP_STATUS;

    if ((state & DSP_PENDING) != 0) {
        return KERR_BUSY;
    }
    if ((state & DSP_STATE) == DSP_FACTORY) {
        return 0;
    }
    if ((state & DSP_STATE) != DSP_STOPPED ||
        __builtin_mmio_write32(CONS32_DSP_COMMAND, DSP_RESTORE) != 0) {
        return KERR_IO;
    }
    for (uint32_t i = 0; i < 128; i++) {
        state = *CONS32_DSP_STATUS;
        if ((state & DSP_PENDING) == 0) {
            return (state & DSP_STATE) == DSP_FACTORY ? 0 : KERR_IO;
        }
    }
    return KERR_IO;
}

/* Make factory MMIO available again even between programs which do not use
 * LIBSND. A new owner can perform the same transition before idle runs. */
void sound_idle(void)
{
    if (!cleanup) {
        return;
    }
    kernel_lock();
    if (!owner && cleanup) {
        owner = sched_current();
        kernel_unlock();
        int32_t result = finish_cleanup();
        kernel_lock();
        cleanup = result != 0;
        owner = NULL;
    }
    kernel_unlock();
}
#endif

int32_t SoundAcquire(void)
{
    Task *current;
    int32_t result = 0;

    kernel_lock();
    current = sched_current();
    if (current->entry->id == 0) {
        result = KERR_INVALID;
    } else if (owner != NULL && owner != current) {
        result = KERR_BUSY;
    } else {
        owner = current;
    }
#if __CONS32_PROFILE__
    if (result == 0 && cleanup) {
        if (!sched_can_block_locked()) {
            owner = NULL;
            kernel_unlock();
            return KERR_BUSY;
        }
        kernel_unlock();
        result = finish_cleanup();
        kernel_lock();
        if (result == 0) {
            cleanup = false;
        } else {
            owner = NULL;
        }
    }
#endif
    kernel_unlock();
    return result;
}

#if __CONS32_PROFILE__
bool sound_owned(const Task *task)
{
    return owner == task;
}
#endif

static void silence(void)
{
    uint32_t index;

    for (index = 0; index < 8; index++) {
        *CONS32_CHANNEL_CONTROL(index) = 0;
        if (dsp_id == 0) {
            *CONS32_VOICE_CONTROL(index) = 0;
        }
    }
    if (machine_compact) {
        for (; index < CONS32_COMPACT_VOICES; index++) {
            *CONS32_COMPACT_CONTROL(index) = 0;
        }
    }
    *CONS32_SOUND_FILTER_MODE = 0;
#if __CONS32_PROFILE__
    if (dsp_id != 0) {
        cleanup = true;
        __builtin_mmio_write32(CONS32_DSP_COMMAND, DSP_QUIET);
    }
#endif
}

void sound_task_end(Task *task)
{
    if (owner != task) {
        return;
    }
    silence();
    owner = NULL;
}

/* The hold of a lent screen's borrower (spec/abi/kernel-v6.md#the-hold-key) silences sound as
 * task end does and frees the claim, so the lender may take it. A SoundWait of task ends with
 * KERR_BUSY, since no sound interrupt comes once silenced. Returns whether task held the claim. */
bool sound_hold(Task *task)
{
    if (owner != task) {
        return false;
    }
    silence();
    owner = NULL;
#if __CONS32_PROFILE__
    sound_wait_end(task);
#endif
    return true;
}

/* GraphicsResume gives a resumed task back the claim the hold took, unless another task has
 * taken it since. */
void sound_resume(Task *task)
{
    if (owner == NULL) {
        owner = task;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
