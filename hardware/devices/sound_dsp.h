// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CONS32_SOUND_DSP_H
#define CONS32_SOUND_DSP_H

#include "sound_internal.h"

/* Keep the outer device ABI unchanged. Compact samples occupy 256 KiB and
 * their twelve register rows occupy the next 768 bytes. This private storage
 * is unreachable from the sample port or the synth instruction address space. */
#define DSP_BASE (SOUND_RAM_OFFSET + COMPACT_PCM_BYTES + 1024u)
#define DSP_MAJOR_2 UINT32_C(0x80000000)

enum dsp_word {
    DSP_MODE, DSP_PENDING, DSP_SERIAL, DSP_GENERATION, DSP_INSTALLED, DSP_SHAPE,
    DSP_PATCH, DSP_CURSOR, DSP_STAGED, DSP_COST, DSP_FAULT, DSP_FRAME, DSP_PROBE,
    DSP_PRIME_TICKS, DSP_EDGE_ADDR, DSP_EDGE_DATA, DSP_AGE, DSP_FAILURE, DSP_RING,
    DSP_LEFT, DSP_RIGHT, DSP_SEND, DSP_DRY_L, DSP_DRY_R, DSP_FACTORY_ACTIVE,
    DSP_READBACK,
    DSP_EDITS = DSP_READBACK + 8,
    DSP_CODE = DSP_EDITS + 32,
    DSP_DEFAULTS = DSP_CODE + 512,
    DSP_TABLE = DSP_DEFAULTS + 256,
    DSP_PARAMS = DSP_TABLE + 8192,
    DSP_LOCAL = DSP_PARAMS + 256,
    DSP_CONTEXT = DSP_LOCAL + 384,
    DSP_DELAY = DSP_CONTEXT + 4 * 11,
    DSP_END = DSP_DELAY + 32768
};

_Static_assert(DSP_BASE + DSP_END * 4 <= CONS32_VIDEO_OFFSET, "DSP fits compact private allocation");

enum dsp_mode { DSP_FACTORY, DSP_STOPPED, DSP_LOADING, DSP_PRIME, DSP_RUNNING, DSP_FAILED };
enum dsp_command {
    DSP_STOP = 1, DSP_BEGIN, DSP_COMMIT, DSP_RUN, DSP_APPLY, DSP_QUIET, DSP_RESTORE, DSP_DROP
};

typedef struct {
    uint32_t length;
    uint32_t voices;
    uint32_t control;
    uint32_t effects;
    uint32_t stride;
    bool extended;
} DspShape;

static inline DspShape dsp_shape(uint32_t shape)
{
    uint32_t n = ((shape >> 8) & 31) + 1;
    uint32_t stride = n == 4 ? 64 : n == 8 ? 32 : n <= 16 ? 16 : 8;
    return (DspShape){(shape & 255) + 1, n, ((shape >> 16) & 255) * 4,
                      ((shape >> 24) & 127) * 4, stride, (shape & DSP_MAJOR_2) != 0};
}

static inline uint32_t dsp_cost(DspShape shape)
{
    return shape.voices * shape.length + shape.control + shape.effects;
}

static inline uint32_t dsp_get(const uint8_t *state, uint32_t index)
{
    return le_read(state + DSP_BASE + 4 * index);
}

static inline void dsp_put(uint8_t *state, uint32_t index, uint32_t value)
{
    le_write(state + DSP_BASE + 4 * index, value);
}

static inline int32_t dsp_signed(uint32_t value)
{
    return value <= INT32_MAX ? (int32_t)value : -1 - (int32_t)(UINT32_MAX - value);
}

static inline int32_t dsp_clip21(int32_t value)
{
    return value < -1048576 ? -1048576 : value > 1048575 ? 1048575 : value;
}

static inline bool dsp_port(uint32_t offset)
{
    return offset >= 0x600 && offset <= 0x62c;
}

void sound_dsp_reset(uint8_t *state);
bool sound_dsp_valid(const uint8_t *state);
uint32_t sound_dsp_probe(uint8_t *state, uint32_t offset, bool write, uint32_t data);
uint64_t sound_dsp_read(const uint8_t *state, uint32_t offset);
uint64_t sound_dsp_write(uint8_t *state, uint32_t offset, uint32_t data);
void sound_dsp_apply_write(uint8_t *state, uint32_t offset, uint32_t data);
void sound_dsp_progress(uint8_t *state, uint32_t edges);
void sound_dsp_frame(uint8_t *state, SoundMix *mix);

#endif
