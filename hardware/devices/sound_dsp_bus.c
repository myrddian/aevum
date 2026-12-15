// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sound_dsp.h"

#include "sound_pcm.h"

#include <string.h>

enum port {
    DSP_ID_REG = 0x600, COMMAND = 0x604, STATUS = 0x608, GENERATION = 0x60c,
    SHAPE = 0x610, IMAGE = 0x614, PARAM = 0x618, COUNTS = 0x61c, COST = 0x620,
    FAULT = 0x624, FRAME = 0x628, PATCH_ID = 0x62c
};

static uint32_t image_words(uint32_t shape)
{
    return shape & DSP_MAJOR_2 ? 8960 : 1024;
}

static bool legal_shape(uint32_t value)
{
    DspShape shape = dsp_shape(value);
    uint32_t gaps = 8 * ((shape.control != 0) + (shape.effects != 0));
    return !(value & 0xe000) && shape.voices % 4 == 0 &&
           (shape.extended || (shape.control == 0 && shape.effects == 0)) &&
           shape.length + shape.control + shape.effects <= 512 && dsp_cost(shape) + gaps <= 1280;
}

void sound_dsp_reset(uint8_t *state)
{
    memset(state + DSP_BASE, 0, 4 * DSP_END);
}

bool sound_dsp_valid(const uint8_t *state)
{
    uint32_t mode = dsp_get(state, DSP_MODE);
    uint32_t shape = dsp_get(state, DSP_SHAPE);
    uint32_t cursor = dsp_get(state, DSP_CURSOR);
    uint32_t installed = dsp_get(state, DSP_INSTALLED);
    if (mode > DSP_FAILED || dsp_get(state, DSP_PENDING) > DSP_DROP ||
        dsp_get(state, DSP_STAGED) > 32 || dsp_get(state, DSP_PROBE) > 2 ||
        dsp_get(state, DSP_SERIAL) > 65535 || dsp_get(state, DSP_RING) >= 32768 ||
        dsp_get(state, DSP_PRIME_TICKS) > 24 || dsp_get(state, DSP_AGE) > 348 ||
        dsp_get(state, DSP_COST) > 1280 || installed > 1 || (shape && !legal_shape(shape))) {
        return false;
    }
    if (!installed) {
        return mode != DSP_RUNNING && mode != DSP_PRIME &&
               (mode == DSP_LOADING ? cursor <= image_words(shape) : cursor == 0);
    }
    return mode != DSP_LOADING && shape && dsp_get(state, DSP_PATCH) &&
           dsp_get(state, DSP_GENERATION) && cursor == image_words(shape);
}

/* Any unrelated audio transaction cancels the query. Inspection never calls here. */
uint32_t sound_dsp_probe(uint8_t *state, uint32_t offset, bool write, uint32_t data)
{
    uint32_t probe = dsp_get(state, DSP_PROBE);
    if (write && offset == 0x1c && !probe && data == 0x44535000) {
        dsp_put(state, DSP_PROBE, 1);
    } else if (write && offset == 0x1c && probe == 1 && data == 0xba5e1000) {
        dsp_put(state, DSP_PROBE, 2);
    } else if (probe) {
        dsp_put(state, DSP_PROBE, 0);
    }
    return !write && offset == 0x1c && probe == 2 ? 0x44531000 : 0;
}

uint64_t sound_dsp_read(const uint8_t *state, uint32_t offset)
{
    uint32_t mode = dsp_get(state, DSP_MODE);
    uint32_t pending = dsp_get(state, DSP_PENDING);
    uint32_t installed = dsp_get(state, DSP_INSTALLED);
    if (offset < DSP_ID_REG) {
        if (mode != DSP_FACTORY) {
            return CONS32_BUS_READY;
        }
        uint32_t voice = (offset - 0x400) / 64;
        uint32_t reg = offset % 64 / 4;
        if (reg < VOICE_ENV) {
            return CONS32_BUS_READY | sound_voice_read(state, voice, reg);
        }
        uint32_t view = dsp_get(state, DSP_READBACK + voice);
        return CONS32_BUS_READY | ((view >> (8 * (reg - VOICE_ENV))) & 255);
    }
    switch (offset) {
    case DSP_ID_REG:
        return CONS32_BUS_READY | 0x44535002;
    case STATUS:
        return CONS32_BUS_READY | mode | installed << 3 | (pending ? 16u : 0u) |
               (pending == DSP_APPLY ? 32u : 0u) | dsp_get(state, DSP_SERIAL) << 16;
    case GENERATION:
        return CONS32_BUS_READY | (installed ? dsp_get(state, DSP_GENERATION) : 0);
    case SHAPE:
        return CONS32_BUS_READY | dsp_get(state, DSP_SHAPE);
    case COUNTS:
        return CONS32_BUS_READY | dsp_get(state, DSP_CURSOR) | dsp_get(state, DSP_STAGED) << 16;
    case COST:
        return CONS32_BUS_READY | (dsp_get(state, DSP_COST) * 65537u);
    case FAULT:
        return CONS32_BUS_READY | dsp_get(state, DSP_FAULT);
    case FRAME:
        return CONS32_BUS_READY | dsp_get(state, DSP_FRAME);
    case PATCH_ID:
        return CONS32_BUS_READY | dsp_get(state, DSP_PATCH);
    default:
        return BUS_REFUSAL(DIRECTION);
    }
}

static uint64_t check_command(const uint8_t *state, uint32_t mode, uint32_t cmd)
{
    if (!cmd || cmd > DSP_DROP ||
        (cmd == DSP_COMMIT && mode == DSP_LOADING && (!dsp_get(state, DSP_PATCH) ||
         dsp_get(state, DSP_CURSOR) != image_words(dsp_get(state, DSP_SHAPE)))) ||
        (cmd == DSP_APPLY && mode == DSP_RUNNING && !dsp_get(state, DSP_STAGED))) {
        return BUS_REFUSAL(VALUE);
    }
    if (cmd != DSP_QUIET && dsp_get(state, DSP_PENDING)) {
        return BUS_REFUSAL(BUSY);
    }
    bool busy = false;
    switch (cmd) {
    case DSP_STOP:
        busy = mode == DSP_LOADING || mode == DSP_PRIME;
        break;
    case DSP_BEGIN:
    case DSP_DROP:
        busy = mode != DSP_STOPPED;
        break;
    case DSP_COMMIT:
        busy = mode != DSP_LOADING;
        break;
    case DSP_RUN:
        busy = !dsp_get(state, DSP_INSTALLED) || (mode != DSP_STOPPED && mode != DSP_FACTORY);
        break;
    case DSP_APPLY:
        busy = mode != DSP_RUNNING;
        break;
    }
    return busy ? BUS_REFUSAL(BUSY) : CONS32_BUS_READY;
}

static uint64_t check_write(const uint8_t *state, uint32_t offset, uint32_t data)
{
    uint32_t mode = dsp_get(state, DSP_MODE);
    bool pending = dsp_get(state, DSP_PENDING) != 0;
    uint32_t shape = dsp_get(state, DSP_SHAPE);
    bool loading = mode == DSP_LOADING && !pending;
    if (offset < DSP_ID_REG) {
        uint32_t reg = offset % 64 / 4;
        if (reg >= VOICE_ENV) {
            return BUS_REFUSAL(DIRECTION);
        }
        if (!sound_voice_value_valid(reg, data)) {
            return BUS_REFUSAL(VALUE);
        }
        return mode == DSP_FACTORY && !pending ? CONS32_BUS_READY : BUS_REFUSAL(BUSY);
    }
    switch (offset) {
    case COMMAND:
        return check_command(state, mode, data);
    case SHAPE:
        if (!legal_shape(data)) {
            return BUS_REFUSAL(VALUE);
        }
        return loading && !shape ? CONS32_BUS_READY : BUS_REFUSAL(BUSY);
    case PATCH_ID:
        if (!data) {
            return BUS_REFUSAL(VALUE);
        }
        return loading && shape && !dsp_get(state, DSP_PATCH) ? CONS32_BUS_READY : BUS_REFUSAL(BUSY);
    case IMAGE:
        if (mode == DSP_LOADING && dsp_get(state, DSP_CURSOR) == image_words(shape)) {
            return BUS_REFUSAL(VALUE);
        }
        return loading && dsp_get(state, DSP_PATCH) ? CONS32_BUS_READY : BUS_REFUSAL(BUSY);
    case PARAM: {
        DspShape config = dsp_shape(shape);
        if (mode == DSP_RUNNING && !config.control && !config.effects &&
            (data >> 24) >= config.voices * config.stride) {
            return BUS_REFUSAL(VALUE);
        }
        if (mode != DSP_RUNNING || pending) {
            return BUS_REFUSAL(BUSY);
        }
        return dsp_get(state, DSP_STAGED) == 32 ? BUS_REFUSAL(FULL) : CONS32_BUS_READY;
    }
    default:
        return BUS_REFUSAL(DIRECTION);
    }
}

static void upload(uint8_t *state, uint32_t word)
{
    uint32_t i = dsp_get(state, DSP_CURSOR);
    uint32_t length = dsp_get(state, DSP_SHAPE) & DSP_MAJOR_2 ? 512 : 256;
    if (i < length) {
        dsp_put(state, DSP_CODE + i, word);
    } else if (i < length + 256) {
        dsp_put(state, DSP_DEFAULTS + (i - length), word & SOUND_PHASE_MASK);
    } else {
        dsp_put(state, DSP_TABLE + (i - length - 256), word & 65535);
    }
    dsp_put(state, DSP_CURSOR, i + 1);
}

void sound_dsp_apply_write(uint8_t *state, uint32_t offset, uint32_t data)
{
    switch (offset) {
    case COMMAND:
        if (data == DSP_BEGIN || data == DSP_DROP) {
            dsp_put(state, DSP_INSTALLED, 0);
            dsp_put(state, DSP_SHAPE, 0);
            dsp_put(state, DSP_PATCH, 0);
            dsp_put(state, DSP_CURSOR, 0);
            dsp_put(state, DSP_MODE, data == DSP_BEGIN ? DSP_LOADING : DSP_STOPPED);
            dsp_put(state, DSP_SERIAL, (dsp_get(state, DSP_SERIAL) + 1) & 65535);
        } else if (data == DSP_APPLY && dsp_get(state, DSP_MODE) == DSP_FAILED) {
            dsp_put(state, DSP_SERIAL, (dsp_get(state, DSP_SERIAL) + 1) & 65535);
        } else {
            dsp_put(state, DSP_PENDING, data);
        }
        break;
    case SHAPE:
        dsp_put(state, DSP_SHAPE, data);
        break;
    case PATCH_ID:
        dsp_put(state, DSP_PATCH, data);
        break;
    case IMAGE:
        upload(state, data);
        break;
    case PARAM:
        if (dsp_get(state, DSP_MODE) == DSP_RUNNING) {
            uint32_t n = dsp_get(state, DSP_STAGED);
            dsp_put(state, DSP_EDITS + n, data);
            dsp_put(state, DSP_STAGED, n + 1);
        }
        break;
    default:
        sound_voice_write(state, (offset - 0x400) / 64, offset % 64 / 4, data);
        dsp_put(state, DSP_FACTORY_ACTIVE, 1);
        break;
    }
}

uint64_t sound_dsp_write(uint8_t *state, uint32_t offset, uint32_t data)
{
    uint64_t reply = check_write(state, offset, data);
    if (reply == CONS32_BUS_READY) {
        /* Bus validation sees pre-edge state. A write accepted exactly on a tick
         * enters the new interval only after the previous interval retires. */
        if (sound_pcm_due(state)) {
            dsp_put(state, DSP_EDGE_ADDR, offset);
            dsp_put(state, DSP_EDGE_DATA, data);
        } else {
            sound_dsp_apply_write(state, offset, data);
        }
    }
    return reply;
}
