// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
#include "internal.h"

#include <kernel.h>
#include <aevum_dsp.h>
#include "../include/address_limit.h"

typedef uint32_t (*DspVersionFn)(void);

static uint32_t version(void)
{
    DspVersionFn query = (DspVersionFn)SymLookup("SoundDspVersion");
    return query == 0 ? 0 : query();
}

/* A reader may be racing a loader. Never return a staged ID as installed. */
AevumDeviceStatus snd_dsp_info(SndDspInfo *out)
{
    if (!snd_buffer(out, sizeof(*out), 4)) {
        return AEVUM_DEVICE_INVALID;
    }
    out->version = version();
    if (!out->version) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }
    for (uint32_t i = 0; i < 4; i++) {
        out->status = *AEVUM_DSP_STATUS;
        out->generation = *AEVUM_DSP_GENERATION;
        out->patch_id = out->generation ? *AEVUM_DSP_PATCH : 0;
        out->shape = out->generation ? *AEVUM_DSP_SHAPE : 0;
        out->cost = *AEVUM_DSP_COST;
        out->fault = *AEVUM_DSP_FAULT;
        out->frame = *AEVUM_DSP_FRAME;
        if (out->generation == *AEVUM_DSP_GENERATION && out->status == *AEVUM_DSP_STATUS) {
            return AEVUM_DEVICE_OK;
        }
    }
    return AEVUM_DEVICE_BUSY;
}

static AevumDeviceStatus command(uint32_t code, uint32_t expected)
{
    uint32_t sequence = *AEVUM_DSP_STATUS >> 16;
    if (__builtin_mmio_write32(AEVUM_DSP_COMMAND, code)) {
        return AEVUM_DEVICE_REFUSED;
    }
    /* A delay image needs 24 priming ticks. Bound both a stopped sample
     * clock and a missing command completion. Interrupts remain enabled. */
    uint32_t start = *AEVUM_DSP_FRAME;
    for (uint32_t i = 0; i < 4096; i++) {
        // A protected task can be preempted between these reads.
        // Always sample completion after the clock used for timeout.
        uint32_t elapsed = *AEVUM_DSP_FRAME - start;
        uint32_t status = *AEVUM_DSP_STATUS;
        if ((status >> 16) != sequence && !(status & DSP_PENDING)) {
            return (status & DSP_STATE) == expected ? 0 : AEVUM_DEVICE_IO;
        }
        if (elapsed >= 64) {
            break;
        }
    }
    return AEVUM_DEVICE_IO;
}

static AevumDeviceStatus silence_error(AevumDeviceStatus problem)
{
    (void)command(DSP_QUIET, DSP_STOPPED);
    return problem;
}

static AevumDeviceStatus prepare(void)
{
    AevumDeviceStatus status = snd_owner();
    if (status) {
        return status;
    }
    if (!version()) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
    }
    for (uint32_t i = 0; i < SND_CHANNELS; i++) {
        if (snd_session.voices[i].role != SND_LANE_FREE) {
            return AEVUM_DEVICE_BUSY;
        }
    }
    return AEVUM_DEVICE_OK;
}

/* Write words to one DSP port in order. False means that the port refused a word.
 * In user mode every scalar store traps to the kernel, but one trap moves up to 4,096
 * words of an OUTW. */
static bool send_words(volatile uint32_t *port, const uint32_t *words, uint32_t count)
{
#if __AEVUM_PROFILE__
    /* One OUTW retains the exact residual count on a rejected word.
     * The VxD rechecks the sound claim for every bounded port burst. */
    if (program_limit() == 0xF0000000u && snd_can_output_words((const uint8_t *)words, count)) {
        return __builtin_outw(port, words, count) == 0;
    }
#endif
    for (uint32_t i = 0; i < count; i++) {
        if (__builtin_mmio_write32(port, words[i])) {
            return false;
        }
    }
    return true;
}

static AevumDeviceStatus install(const uint32_t *h)
{
    uint32_t old = *AEVUM_DSP_GENERATION;
    AevumDeviceStatus status = command(DSP_STOP, DSP_STOPPED);
    if (!status) {
        status = command(DSP_BEGIN, DSP_LOADING);
    }
    if (status) {
        return status;
    }
    if (__builtin_mmio_write32(AEVUM_DSP_SHAPE, h[3]) ||
        __builtin_mmio_write32(AEVUM_DSP_PATCH, h[2])) {
        return AEVUM_DEVICE_REFUSED;
    }
    if (!send_words(AEVUM_DSP_IMAGE, h + 8, h[5])) {
        return AEVUM_DEVICE_REFUSED;
    }
    status = command(DSP_COMMIT, DSP_STOPPED);
    if (status) {
        return status;
    }
    if (!(*AEVUM_DSP_STATUS & DSP_VALID) || *AEVUM_DSP_GENERATION == old ||
        *AEVUM_DSP_PATCH != h[2] || *AEVUM_DSP_SHAPE != h[3]) {
        return AEVUM_DEVICE_IO;
    }
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus snd_dsp_load(const void *file, uint32_t bytes)
{
    AevumDeviceStatus status = snd_dsp_validate(file, bytes);
    if (status) {
        return status;
    }
    uint32_t id = version();
    if (!id || (bytes == SND_DSP_V2_BYTES && id != 0x44535002u)) {
        return AEVUM_DEVICE_FAULT_UNAVAILABLE;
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

AevumDeviceStatus snd_dsp_play(uint32_t patch_id, uint32_t generation)
{
    AevumDeviceStatus status = prepare();
    if (status) {
        return status;
    }
    if (!generation || generation != *AEVUM_DSP_GENERATION || patch_id != *AEVUM_DSP_PATCH) {
        return AEVUM_DEVICE_LOST;
    }
    if ((*AEVUM_DSP_STATUS & DSP_STATE) == DSP_RUNNING) {
        return AEVUM_DEVICE_BUSY;
    }
    snd_session.dsp = true;
    status = command(DSP_RUN, DSP_RUNNING);
    if (status) {
        return silence_error(status);
    }
    snd_session.dsp_generation = generation;
    return AEVUM_DEVICE_OK;
}

AevumDeviceStatus snd_dsp_apply(const SndDspEdit *batch, uint32_t count)
{
    uint32_t words[SND_DSP_BATCH];
    AevumDeviceStatus status = snd_owner();
    if (status) {
        return status;
    }
    if (!count || count > SND_DSP_BATCH || !snd_buffer(batch, count*sizeof(*batch), 4)) {
        return AEVUM_DEVICE_INVALID;
    }
    if (!snd_session.dsp || *AEVUM_DSP_GENERATION != snd_session.dsp_generation ||
        (*AEVUM_DSP_STATUS & DSP_STATE) != DSP_RUNNING) {
        return AEVUM_DEVICE_LOST;
    }
    uint32_t shape = *AEVUM_DSP_SHAPE;
    uint32_t voices = ((shape >> 8) & 31u) + 1;
    uint32_t used = (shape & 0x7fff0000u) ? 256u : voices * snd_dsp_stride(shape);
    for (uint32_t i = 0; i < count; i++) {
        if (batch[i].index >= used || batch[i].value > 0xffffffu) {
            return AEVUM_DEVICE_INVALID;
        }
        words[i] = (batch[i].index << 24) | batch[i].value;
    }
    if (!send_words(AEVUM_DSP_PARAM, words, count)) {
        return silence_error(AEVUM_DEVICE_REFUSED);
    }
    status = command(DSP_APPLY, DSP_RUNNING);
    return status ? silence_error(status) : 0;
}

AevumDeviceStatus snd_dsp_stop(void)
{
    AevumDeviceStatus status = snd_owner();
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

AevumDeviceStatus snd_dsp_drop(void)
{
    AevumDeviceStatus status = prepare();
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
