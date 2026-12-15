// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sound_dsp.h"

#include <string.h>

static void clear_factory(uint8_t *state)
{
    for (uint32_t v = 0; v < CONS32_SOUND_VOICE_COUNT; v++) {
        uint32_t base = sound_voice_index(v);
        for (uint32_t i = 0; i < SOUND_VOICE_WORDS; i++) {
            sound_write(state, base + i, i == VOICE_LFSR ? SOUND_LFSR_MASK : 0);
        }
        dsp_put(state, DSP_READBACK + v, 0);
    }
    dsp_put(state, DSP_FACTORY_ACTIVE, 0);
}

static void launch_factory(uint8_t *state)
{
    if (!dsp_get(state, DSP_FACTORY_ACTIVE)) {
        return;
    }
    /* The previous scan's oscillator and envelope become visible now. Hidden
     * envelope counters already consumed all intervening writes in bus order. */
    for (uint32_t v = 0; v < CONS32_SOUND_VOICE_COUNT; v++) {
        uint32_t value = sound_voice_read(state, v, VOICE_ENV) |
                         (sound_voice_read(state, v, VOICE_OSC) << 8);
        dsp_put(state, DSP_READBACK + v, value);
    }
    SoundMix next = {0};
    sound_voice_frame(state, &next);
    dsp_put(state, DSP_LEFT, (uint32_t)next.left);
    dsp_put(state, DSP_RIGHT, (uint32_t)next.right);
    dsp_put(state, DSP_SEND, (uint32_t)next.filter_in);
}

static void prime(uint8_t *state)
{
    bool delay = dsp_shape(dsp_get(state, DSP_SHAPE)).effects != 0;
    /* No access to private history during PRIME. Clear it in one operation,
     * retaining the RTL's full 24-tick clear time on the visible interface. */
    memset(state + DSP_BASE + 4 * DSP_LOCAL, 0, 4 * ((delay ? DSP_END : DSP_DELAY) - DSP_LOCAL));
    memcpy(state + DSP_BASE + 4 * DSP_PARAMS, state + DSP_BASE + 4 * DSP_DEFAULTS, 4 * 256);
    dsp_put(state, DSP_RING, 0);
    dsp_put(state, DSP_PRIME_TICKS, delay ? 24 : 1);
    dsp_put(state, DSP_MODE, DSP_PRIME);
}

static void apply(uint8_t *state)
{
    uint32_t n = dsp_get(state, DSP_STAGED);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t edit = dsp_get(state, DSP_EDITS + i);
        dsp_put(state, DSP_PARAMS + (edit >> 24), edit & SOUND_PHASE_MASK);
    }
}

static void complete(uint8_t *state, uint32_t cmd, bool bad)
{
    if (cmd == DSP_RUN && !bad) {
        if (dsp_get(state, DSP_MODE) != DSP_PRIME) {
            prime(state);
            return;
        }
        uint32_t ticks = dsp_get(state, DSP_PRIME_TICKS) - 1;
        dsp_put(state, DSP_PRIME_TICKS, ticks);
        if (ticks) {
            return;
        }
        dsp_put(state, DSP_MODE, DSP_RUNNING);
        dsp_put(state, DSP_COST, 0);
        dsp_put(state, DSP_FAULT, 0);
    }
    if (cmd == DSP_QUIET || cmd == DSP_RESTORE) {
        clear_factory(state);
        if (!dsp_get(state, DSP_INSTALLED)) {
            dsp_put(state, DSP_SHAPE, 0);
            dsp_put(state, DSP_PATCH, 0);
            dsp_put(state, DSP_CURSOR, 0);
        }
    }
    switch (cmd) {
    case DSP_STOP: case DSP_QUIET: case DSP_RESTORE:
        dsp_put(state, DSP_MODE, cmd == DSP_RESTORE ? DSP_FACTORY : DSP_STOPPED);
        break;
    case DSP_COMMIT: {
        uint32_t generation = dsp_get(state, DSP_GENERATION) + 1;
        dsp_put(state, DSP_GENERATION, generation ? generation : 1);
        dsp_put(state, DSP_INSTALLED, 1);
        dsp_put(state, DSP_MODE, DSP_STOPPED);
        dsp_put(state, DSP_FAULT, 0);
        break;
    }
    case DSP_APPLY:
        if (!bad) {
            apply(state);
        }
        break;
    }
    dsp_put(state, DSP_SERIAL, (dsp_get(state, DSP_SERIAL) + 1) & 65535);
    dsp_put(state, DSP_PENDING, 0);
}

void sound_dsp_frame(uint8_t *state, SoundMix *mix)
{
    uint32_t mode = dsp_get(state, DSP_MODE);
    uint32_t cmd = dsp_get(state, DSP_PENDING);
    uint32_t failure = dsp_get(state, DSP_FAILURE);
    if (mode == DSP_RUNNING && !failure && dsp_get(state, DSP_AGE) < 348) {
        failure = 3;
    }
    if (failure) {
        dsp_put(state, DSP_MODE, DSP_FAILED);
        dsp_put(state, DSP_FAULT, failure);
    } else if ((!cmd || cmd == DSP_APPLY) && (mode == DSP_RUNNING || mode == DSP_FACTORY)) {
        mix->left += dsp_clip21(dsp_signed(dsp_get(state, DSP_LEFT)));
        mix->right += dsp_clip21(dsp_signed(dsp_get(state, DSP_RIGHT)));
        mix->filter_in += dsp_clip21(dsp_signed(dsp_get(state, DSP_SEND)));
        if (mode == DSP_RUNNING) {
            dsp_put(state, DSP_COST, dsp_cost(dsp_shape(dsp_get(state, DSP_SHAPE))));
            dsp_put(state, DSP_RING, (dsp_get(state, DSP_RING) + 2) & 32767);
        }
    }
    if (cmd) {
        complete(state, cmd, failure != 0);
    }
    if (cmd || failure) {
        dsp_put(state, DSP_STAGED, 0);
    }
    dsp_put(state, DSP_FRAME, dsp_get(state, DSP_FRAME) + 1);
    dsp_put(state, DSP_FAILURE, 0);
    dsp_put(state, DSP_AGE, 0);
    dsp_put(state, DSP_LEFT, 0);
    dsp_put(state, DSP_RIGHT, 0);
    dsp_put(state, DSP_SEND, 0);
    if (dsp_get(state, DSP_MODE) == DSP_FACTORY) {
        launch_factory(state);
    }
    uint32_t addr = dsp_get(state, DSP_EDGE_ADDR);
    if (addr) {
        sound_dsp_apply_write(state, addr, dsp_get(state, DSP_EDGE_DATA));
        dsp_put(state, DSP_EDGE_ADDR, 0);
    }
}
