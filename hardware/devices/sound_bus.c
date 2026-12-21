/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "graphics_layout.h"
#include "sound_dsp.h"

enum sound_register_offset {
    SRAM_ADDR = 0,
    SRAM_DATA = 4,
    MASTER = 8,
    STATUS = 12,
    CUTOFF = 16,
    RESONANCE = 20,
    FILTER_MODE = 24,
    RAMP_STATUS = 28,
    CHANNEL = 0x100,
    VOICE = 0x400,
    BANK_STRIDE = 0x40
};

static bool in_bank(uint32_t offset, uint32_t base, uint32_t count, uint32_t last_register)
{
    return offset >= base && offset < base + count * BANK_STRIDE &&
           offset % BANK_STRIDE <= last_register;
}

static bool compact_channel(uint32_t offset)
{
    return in_bank(offset, CHANNEL, COMPACT_PCM_CHANNELS, 0x3c) && offset % BANK_STRIDE != 0x0c;
}

bool sound_register_mapped(const uint8_t *state, uint32_t offset)
{
    if (offset & 3u) {
        return false;
    }
    /* The board checks width before decoding any word within the sound page. */
    return graphics_is_compact(state) ? offset < 0x1000 :
           offset <= FILTER_MODE || in_bank(offset, CHANNEL, CONS32_SOUND_CHANNEL_COUNT, 0x20) ||
           in_bank(offset, VOICE, CONS32_SOUND_VOICE_COUNT, 0x24);
}

static uint64_t sound_read_register(const uint8_t *state, uint32_t offset)
{
    if (offset & 3u) {
        return BUS_FAILURE;
    }
    switch (offset) {
    case SRAM_ADDR:
        return CONS32_BUS_READY | sound_read(state, SOUND_SRAM_ADDR);
    case SRAM_DATA:
        return CONS32_BUS_READY |
               le_read(state + sound_sram_offset(state) + sound_read(state, SOUND_SRAM_ADDR));
    case MASTER:
    case STATUS:
    case CUTOFF:
    case RESONANCE:
    case FILTER_MODE:
        return CONS32_BUS_READY | sound_read(state, offset / 4 - 1);
    default:
        break;
    }
    uint32_t reg = offset % BANK_STRIDE / 4;
    if (graphics_is_compact(state)) {
        if (dsp_port(offset) || in_bank(offset, VOICE, CONS32_SOUND_VOICE_COUNT, 0x24)) {
            return sound_dsp_read(state, offset);
        }
        if (offset == RAMP_STATUS) {
            return CONS32_BUS_READY | sound_read(state, SOUND_RAMP_STATUS);
        }
        if (compact_channel(offset)) {
            return CONS32_BUS_READY | sound_compact_read(state, (offset - CHANNEL) / BANK_STRIDE, reg);
        }
    } else if (in_bank(offset, CHANNEL, CONS32_SOUND_CHANNEL_COUNT, 0x20)) {
        return CONS32_BUS_READY | sound_channel_read(state, (offset - CHANNEL) / BANK_STRIDE, reg);
    }
    if (in_bank(offset, VOICE, CONS32_SOUND_VOICE_COUNT, 0x24)) {
        return CONS32_BUS_READY | sound_voice_read(state, (offset - VOICE) / BANK_STRIDE, reg);
    }
    return BUS_FAILURE;
}

static uint32_t sample_bytes(const uint8_t *state)
{
    return graphics_is_compact(state) ? COMPACT_PCM_BYTES : CONS32_SOUND_RAM_BYTES;
}

static bool sample_word_address(const uint8_t *state, uint32_t address)
{
    return !(address & 3u) && address <= sample_bytes(state) - 4;
}

static void advance_sample_address(uint8_t *state)
{
    uint32_t address = sound_read(state, SOUND_SRAM_ADDR);
    sound_write(state, SOUND_SRAM_ADDR, (address + 4) % sample_bytes(state));
}

static bool sound_write_global(uint8_t *state, uint32_t offset, uint32_t data)
{
    switch (offset) {
    case SRAM_ADDR:
        if (!sample_word_address(state, data)) {
            return false;
        }
        sound_write(state, SOUND_SRAM_ADDR, data);
        return true;
    case SRAM_DATA:
        le_write(state + sound_sram_offset(state) + sound_read(state, SOUND_SRAM_ADDR), data);
        advance_sample_address(state);
        return true;
    case MASTER:
        sound_write(state, SOUND_MASTER, data & 0xffffu);
        return true;
    case STATUS:
        sound_write(state, SOUND_STATUS, sound_read(state, SOUND_STATUS) & ~data);
        return true;
    case CUTOFF:
    case RESONANCE:
    case FILTER_MODE: {
        uint32_t limit = offset == CUTOFF ? 2047 : offset == RESONANCE ? 15 : 7;
        if (data > limit) {
            return false;
        }
        sound_write(state, offset / 4 - 1, data);
        return true;
    }
    default:
        return false;
    }
}

uint64_t sound_register_access(uint8_t *state, uint32_t offset, bool write, uint32_t data)
{
    bool compact = graphics_is_compact(state);
    uint32_t overlay = compact ? sound_dsp_probe(state, offset, write, data) : 0;
    if (!write) {
        uint64_t result = sound_read_register(state, offset) | overlay;
        if (offset == SRAM_DATA) {
            advance_sample_address(state);
        }
        return result;
    }
    if (offset & 3u) {
        return BUS_FAILURE;
    }
    if (compact && (dsp_port(offset) || in_bank(offset, VOICE, CONS32_SOUND_VOICE_COUNT, 0x24))) {
        return sound_dsp_write(state, offset, data);
    }
    bool accepted;
    uint32_t reg = offset % BANK_STRIDE / 4;
    if (offset <= FILTER_MODE) {
        accepted = sound_write_global(state, offset, data);
    } else if (compact && offset == RAMP_STATUS) {
        sound_write(state, SOUND_RAMP_STATUS, sound_read(state, SOUND_RAMP_STATUS) & ~data);
        return CONS32_BUS_READY;
    } else if (compact && compact_channel(offset)) {
        if (reg == 8 || reg == 11) {
            return BUS_REFUSAL(DIRECTION);
        }
        accepted = sound_compact_write(state, (offset - CHANNEL) / BANK_STRIDE, reg, data);
    } else if (!compact && in_bank(offset, CHANNEL, CONS32_SOUND_CHANNEL_COUNT, 0x1c)) {
        accepted = sound_channel_write(state, (offset - CHANNEL) / BANK_STRIDE, reg, data);
    } else if (in_bank(offset, VOICE, CONS32_SOUND_VOICE_COUNT, 0x1c)) {
        accepted = sound_voice_write(state, (offset - VOICE) / BANK_STRIDE, reg, data);
    } else if (in_bank(offset, VOICE, CONS32_SOUND_VOICE_COUNT, 0x24) ||
               (!compact && in_bank(offset, CHANNEL, CONS32_SOUND_CHANNEL_COUNT, 0x20))) {
        return BUS_REFUSAL(DIRECTION);
    } else {
        return BUS_FAILURE;
    }
    return accepted ? CONS32_BUS_READY : BUS_REFUSAL(VALUE);
}

uint32_t cons32_sound_peek(const uint8_t *state, uint32_t offset, uint32_t *value)
{
    uint64_t result = sound_read_register(state, offset);
    if (result & (CONS32_BUS_ERROR | CONS32_BUS_REFUSED)) {
        return 0;
    }
    *value = (uint32_t)result;
    return 1;
}

void sound_reset(uint8_t *state)
{
    for (uint32_t offset = SOUND_STATE_OFFSET; offset < SOUND_RAM_OFFSET; offset++) {
        state[offset] = 0;
    }
    sound_write(state, SOUND_MASTER, 0xffffu);
    if (graphics_is_compact(state)) {
        sound_compact_reset(state);
        sound_dsp_reset(state);
    }
    for (uint32_t voice = 0; voice < CONS32_SOUND_VOICE_COUNT; voice++) {
        sound_write(state, sound_voice_index(voice) + VOICE_LFSR, SOUND_LFSR_MASK);
    }
}

uint32_t sound_valid(const uint8_t *state)
{
    bool compact = graphics_is_compact(state);
    if (!sample_word_address(state, sound_read(state, SOUND_SRAM_ADDR)) ||
        sound_read(state, SOUND_MASTER) > 0xffffu ||
        sound_read(state, SOUND_STATUS) > (compact ? 0xfffu : 0xffu) ||
        sound_read(state, SOUND_CUTOFF) > 2047 || sound_read(state, SOUND_RESONANCE) > 15 ||
        sound_read(state, SOUND_FILTER_MODE) > 7 ||
        sound_read(state, SOUND_ACCUMULATOR) >= SOUND_CLOCK_RATE ||
        sound_read(state, SOUND_RING_HEAD) >= CONS32_SAMPLE_CAPACITY ||
        sound_read(state, SOUND_RING_COUNT) > CONS32_SAMPLE_CAPACITY) {
        return 0;
    }
    uint32_t last = compact ? SOUND_NEXT_FRAME : SOUND_FILTER_BAND;
    for (uint32_t word = last + 1; word < SOUND_CHANNEL_BASE; word++) {
        if (sound_read(state, word) != 0) {
            return 0;
        }
    }
    return (!compact || sound_dsp_valid(state)) && sound_filter_valid(state) && sound_voice_valid(state) &&
           (compact ? sound_compact_valid(state) : sound_channel_valid(state));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
