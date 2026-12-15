// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cons32_dsp.h>
#include <cons32_snd.h>
#include <kernel.h>

static void contender(void)
{
    TaskExit(SoundAcquire() == KERR_BUSY ? 0 : 1);
}

/* Leave playback running on purpose. Task exit must silence both engines
 * without dropping the patch. A second invocation has to start in FACTORY. */
int32_t main(void)
{
    uint32_t handle;
    SndDspInfo info;
    static const uint8_t pcm[8] = {127, 127, 127, 127, 129, 129, 129, 129};
    SndSamplePlay loop = {0, 0, 8, 0, 8, 65536u, 128, 0, 0};
    SndDspEdit edits[32];

    if (snd_init() || snd_dsp_info(&info) || (info.status & DSP_STATE) != DSP_FACTORY) {
        return 1;
    }
    if (!info.generation || snd_dsp_play(info.patch_id, info.generation+1) != CONS32_DEVICE_LOST) {
        return 2;
    }
    if (snd_dsp_play(info.patch_id, info.generation) ||
        snd_voice_reserve(0, &handle) != CONS32_DEVICE_BUSY) {
        return 3;
    }
    if (snd_sample_upload(pcm, 8, SND_SAMPLE_S8, &loop.sample) ||
        snd_sample_play(&loop, 0, &handle)) {
        return 4;
    }
    for (uint32_t i = 0; i < 32; i++) {
        edits[i].index = 1;
        edits[i].value = 2048+i;
    }
    edits[31].index = 256;
    if (snd_dsp_apply(edits, 32) != CONS32_DEVICE_INVALID || *CONS32_DSP_COUNTS >> 16) {
        return 5;
    }
    edits[31].index = 1;
    if (snd_dsp_apply(edits, 32) || *CONS32_DSP_COUNTS >> 16 ||
        (*CONS32_DSP_STATUS & DSP_STATE) != DSP_RUNNING) {
        return 6;
    }
    int32_t task = TaskSpawnFn(contender, "try-dsp", TASK_BACKGROUND, 1);
    if (task < 1 || TaskWait(task)) {
        return 7;
    }
    if (snd_dsp_stop() || snd_voice_reserve(0, &handle) ||
        snd_dsp_play(info.patch_id, info.generation) != CONS32_DEVICE_BUSY ||
        snd_voice_stop(handle) || snd_dsp_play(info.patch_id, info.generation)) {
        return 8;
    }
    return 77;
}
