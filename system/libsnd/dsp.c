// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
#include "internal.h"

#include <kernel.h>
#include <cons32_dsp.h>
#include "../include/address_limit.h"

typedef uint32_t (*DspVersionFn)(void);

static uint32_t version(void)
{
    DspVersionFn query = (DspVersionFn)SymLookup("SoundDspVersion");
    return query == 0 ? 0 : query();
}

/* A reader may be racing a loader. Never return a staged ID as installed. */
Cons32DeviceStatus snd_dsp_info(SndDspInfo *out)
{
    if (!snd_buffer(out, sizeof(*out), 4)) {
        return CONS32_DEVICE_INVALID;
    }
    out->version = version();
    if (!out->version) {
        return CONS32_DEVICE_FAULT_UNAVAILABLE;
    }
    for (uint32_t i = 0; i < 4; i++) {
        out->status = *CONS32_DSP_STATUS;
        out->generation = *CONS32_DSP_GENERATION;
        out->patch_id = out->generation ? *CONS32_DSP_PATCH : 0;
        out->shape = out->generation ? *CONS32_DSP_SHAPE : 0;
        out->cost = *CONS32_DSP_COST;
        out->fault = *CONS32_DSP_FAULT;
        out->frame = *CONS32_DSP_FRAME;
        if (out->generation == *CONS32_DSP_GENERATION && out->status == *CONS32_DSP_STATUS) {
            return CONS32_DEVICE_OK;
        }
    }
    return CONS32_DEVICE_BUSY;
}

static Cons32DeviceStatus command(uint32_t code, uint32_t expected)
{
    uint32_t sequence = *CONS32_DSP_STATUS >> 16;
    if (__builtin_mmio_write32(CONS32_DSP_COMMAND, code)) {
        return CONS32_DEVICE_REFUSED;
    }
    /* A delay image needs 24 priming ticks. Bound both a stopped sample
     * clock and a missing command completion. Interrupts remain enabled. */
    uint32_t start = *CONS32_DSP_FRAME;
    for (uint32_t i = 0; i < 4096; i++) {
        // A protected task can be preempted between these reads.
        // Always sample completion after the clock used for timeout.
        uint32_t elapsed = *CONS32_DSP_FRAME - start;
        uint32_t status = *CONS32_DSP_STATUS;
        if ((status >> 16) != sequence && !(status & DSP_PENDING)) {
            return (status & DSP_STATE) == expected ? 0 : CONS32_DEVICE_IO;
        }
        if (elapsed >= 64) {
            break;
        }
    }
    return CONS32_DEVICE_IO;
}

static Cons32DeviceStatus silence_error(Cons32DeviceStatus problem)
{
    (void)command(DSP_QUIET, DSP_STOPPED);
    return problem;
}

static Cons32DeviceStatus prepare(void)
{
    Cons32DeviceStatus status = snd_owner();
    if (status) {
        return status;
    }
    if (!version()) {
        return CONS32_DEVICE_FAULT_UNAVAILABLE;
    }
    for (uint32_t i = 0; i < SND_CHANNELS; i++) {
        if (snd_session.voices[i].role != SND_LANE_FREE) {
            return CONS32_DEVICE_BUSY;
        }
    }
    return CONS32_DEVICE_OK;
}

static Cons32DeviceStatus install(const uint32_t *h)
{
    uint32_t old = *CONS32_DSP_GENERATION;
    Cons32DeviceStatus status = command(DSP_STOP, DSP_STOPPED);
    if (!status) {
        status = command(DSP_BEGIN, DSP_LOADING);
    }
    if (status) {
        return status;
    }
    if (__builtin_mmio_write32(CONS32_DSP_SHAPE, h[3]) ||
        __builtin_mmio_write32(CONS32_DSP_PATCH, h[2])) {
        return CONS32_DEVICE_REFUSED;
    }
#if __CONS32_PROFILE__
    /* One OUTW retains the exact residual count on a rejected word.
     * The VxD rechecks the sound claim for every bounded port burst. */
    if (program_limit() == 0xF0000000u && snd_can_output_words((const uint8_t *)(h + 8), h[5])) {
        if (__builtin_outw(CONS32_DSP_IMAGE, h + 8, h[5])) {
            return CONS32_DEVICE_REFUSED;
        }
    } else
#endif
    {
        for (uint32_t i = 0; i < h[5]; i++) {
            if (__builtin_mmio_write32(CONS32_DSP_IMAGE, h[8+i])) {
                return CONS32_DEVICE_REFUSED;
            }
        }
    }
    status = command(DSP_COMMIT, DSP_STOPPED);
    if (status) {
        return status;
    }
    if (!(*CONS32_DSP_STATUS & DSP_VALID) || *CONS32_DSP_GENERATION == old ||
        *CONS32_DSP_PATCH != h[2] || *CONS32_DSP_SHAPE != h[3]) {
        return CONS32_DEVICE_IO;
    }
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus snd_dsp_load(const void *file, uint32_t bytes)
{
    Cons32DeviceStatus status = snd_dsp_validate(file, bytes);
    if (status) {
        return status;
    }
    uint32_t id = version();
    if (!id || (bytes == SND_DSP_V2_BYTES && id != 0x44535002u)) {
        return CONS32_DEVICE_FAULT_UNAVAILABLE;
    }
    if (!snd_session.owner) {
        status = snd_init();
        if (status) {
            return status;
        }
    }
    status = prepare();
    if (status) {
        return status;
    }
    snd_session.dsp = true;
    status = install(file);
    return status ? silence_error(status) : 0;
}

Cons32DeviceStatus snd_dsp_play(uint32_t patch_id, uint32_t generation)
{
    Cons32DeviceStatus status = prepare();
    if (status) {
        return status;
    }
    if (!generation || generation != *CONS32_DSP_GENERATION || patch_id != *CONS32_DSP_PATCH) {
        return CONS32_DEVICE_LOST;
    }
    if ((*CONS32_DSP_STATUS & DSP_STATE) == DSP_RUNNING) {
        return CONS32_DEVICE_BUSY;
    }
    snd_session.dsp = true;
    status = command(DSP_RUN, DSP_RUNNING);
    if (status) {
        return silence_error(status);
    }
    snd_session.dsp_generation = generation;
    return CONS32_DEVICE_OK;
}

Cons32DeviceStatus snd_dsp_apply(const SndDspEdit *batch, uint32_t count)
{
    Cons32DeviceStatus status = snd_owner();
    if (status) {
        return status;
    }
    if (!count || count > SND_DSP_BATCH || !snd_buffer(batch, count*sizeof(*batch), 4)) {
        return CONS32_DEVICE_INVALID;
    }
    if (!snd_session.dsp || *CONS32_DSP_GENERATION != snd_session.dsp_generation ||
        (*CONS32_DSP_STATUS & DSP_STATE) != DSP_RUNNING) {
        return CONS32_DEVICE_LOST;
    }
    uint32_t shape = *CONS32_DSP_SHAPE;
    uint32_t voices = ((shape >> 8) & 31u) + 1;
    uint32_t used = (shape & 0x7fff0000u) ? 256u : voices * snd_dsp_stride(shape);
    for (uint32_t i = 0; i < count; i++) {
        if (batch[i].index >= used || batch[i].value > 0xffffffu) {
            return CONS32_DEVICE_INVALID;
        }
    }
    for (uint32_t i = 0; i < count; i++) {
        uint32_t word = (batch[i].index << 24) | batch[i].value;
        if (__builtin_mmio_write32(CONS32_DSP_PARAM, word)) {
            return silence_error(CONS32_DEVICE_REFUSED);
        }
    }
    status = command(DSP_APPLY, DSP_RUNNING);
    return status ? silence_error(status) : 0;
}

Cons32DeviceStatus snd_dsp_stop(void)
{
    Cons32DeviceStatus status = snd_owner();
    if (status || !snd_session.dsp) {
        return status;
    }
    status = command(DSP_QUIET, DSP_STOPPED);
    if (!status) {
        status = command(DSP_RESTORE, DSP_FACTORY);
    }
    if (!status) {
        snd_session.dsp = false;
        snd_session.dsp_generation = 0;
    }
    return status;
}

Cons32DeviceStatus snd_dsp_drop(void)
{
    Cons32DeviceStatus status = prepare();
    if (status) {
        return status;
    }
    snd_session.dsp = true;
    status = command(DSP_STOP, DSP_STOPPED);
    if (!status) {
        status = command(DSP_DROP, DSP_STOPPED);
    }
    return status ? silence_error(status) : snd_dsp_stop();
}
