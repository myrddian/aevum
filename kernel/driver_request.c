/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "driver_request.h"
#include "timing.h"
#include "seq_internal.h"
#include "machine_profile.h"
#include <cons32.h>
#include <cons32_snd.h>

#include <string.h>

/* The one request entry of ADR 0076 (kernel ABI v17, Driver requests): a driver number selects a
 * table of operations, as a VxD's service table does. The same call serves privileged and
 * protected callers; the protected kernel sets driver_caller so that a request copies through the
 * caller's tables. */

static int32_t plain_copy_in(void *dst, uint32_t va, uint32_t bytes)
{
    memcpy(dst, (const void *)va, bytes);
    return 0;
}

static int32_t plain_copy_out(uint32_t va, const void *src, uint32_t bytes)
{
    memcpy((void *)va, src, bytes);
    return 0;
}

static bool plain_protected(void)
{
    return false;
}

DriverCaller driver_caller = { &plain_protected, &plain_copy_in, &plain_copy_out };

/* Three voice parameters form a single tracker step. No pointer
 * arguments, owner checked while the interrupt mask covers the writes. */
static int32_t sound_step(uint32_t voice, uint32_t frequency, uint32_t level)
{
    uint32_t enabled = __builtin_rdctx(7);
    int32_t result = KERR_REFUSED;

    if (voice >= 8u || level > 511u) {
        return KERR_INVALID;
    }
    __builtin_di();
    if (!machine_compact && sound_owned(sched_current())) {
        uint32_t control = *CONS32_VOICE_CONTROL(voice) & ~CONS32_VOICE_GATE;

        *CONS32_VOICE_FREQ(voice) = frequency;
        *CONS32_VOICE_VOLUME(voice) = level & 255u;
        *CONS32_VOICE_CONTROL(voice) = control | (level >> 8);
        result = 0;
    }
    if (enabled) {
        __builtin_ei();
    }
    return result;
}

/* Poll a single job without copying a ten-word status structure on
 * every tracker step. Check owner and generation on the same IRQ mask. */
static int32_t job_state(uint32_t handle, uint32_t b, uint32_t c)
{
    uint32_t enabled = __builtin_rdctx(7);
    int32_t result = KERR_INVALID;

    if (b || c) {
        return KERR_INVALID;
    }
    __builtin_di();
    SeqJob *job = seq_find(handle);
    if (job) {
        result = seq_bank_read(seq_channel_of(job), SQ_STATUS) & 255u;
    }
    if (enabled) {
        __builtin_ei();
    }
    return result;
}

static const DriverOp seq_ops[] = { &job_state };
static const DriverTable seq_requests = { seq_ops, 1u };

/* Stage the complete note before changing the gate. In particular, a
 * protected caller can fault in the descriptor without cutting the old
 * note short. No other task can run during the retrigger. */
static int32_t sound_note(uint32_t voice, uint32_t address, uint32_t reserved)
{
    SndVoiceSpec note;
    if (voice >= 8u || reserved || !address || (address & 3u)) {
        return KERR_INVALID;
    }
    if (driver_caller.copy_in(&note, address, sizeof note)) {
        return KERR_FAULT;
    }
    uint32_t wave = note.control & 0xf0u;
    if (note.frequency > 0xffffffu || note.pulse_width > 0xfffu || (note.control & ~0xfeu) ||
        (wave & (wave - 1u)) || note.attack_decay > 255u || note.sustain_release > 255u ||
        note.volume > 255u || note.pan > 255u || note.route > 1u) {
        return KERR_INVALID;
    }
    kernel_lock();
    if (machine_compact || !sound_owned(sched_current())) {
        kernel_unlock();
        return KERR_REFUSED;
    }
    *CONS32_VOICE_CONTROL(voice) = note.control;
    *CONS32_VOICE_FREQ(voice) = note.frequency;
    *CONS32_VOICE_PULSE_WIDTH(voice) = note.pulse_width;
    *CONS32_VOICE_ATTACK_DECAY(voice) = note.attack_decay;
    *CONS32_VOICE_SUSTAIN_RELEASE(voice) = note.sustain_release;
    *CONS32_VOICE_VOLUME(voice) = note.volume;
    *CONS32_VOICE_PAN(voice) = note.pan;
    *CONS32_VOICE_ROUTE(voice) = note.route;
    *CONS32_VOICE_CONTROL(voice) = note.control | CONS32_VOICE_GATE;
    kernel_unlock();
    return 0;
}

static const DriverOp voice_ops[] = { &sound_step, &sound_note };
static const DriverTable sound_requests = { voice_ops, 2u };

static const DriverTable *const drivers[] = {
    NULL, /* 0: no driver */
    &gfx_requests,
    &sound_requests,
    &seq_requests,
};

int32_t DriverRequest(uint32_t driver, uint32_t op, uint32_t a, uint32_t b, uint32_t c)
{
    const DriverTable *table = driver < sizeof drivers / sizeof drivers[0] ? drivers[driver] : NULL;

    if (table == NULL || op >= table->count || table->ops[op] == NULL) {
        return KERR_NO_SERVICE;
    }
    return table->ops[op](a, b, c);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
