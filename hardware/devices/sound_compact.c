/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "sound_internal.h"

/* Build 51 gus12 rows. The compact profile has only 256 KiB behind its sample port.
 * Use the next 768 bytes of the old 2 MiB allocation to keep snapshot offsets fixed.
 * The unmapped +0x0c holds the divider. +0x20 reads CURRENT without owning a copy. */
enum compact_word {
    FIRST, LAST, CURRENT, DIVIDER, RATE, VOLUME, PAN, PCM_MODE,
    POSITION, RAMP, RCTL, PHASE, NEXT_FIRST, NEXT_LAST, NEXT_POS, SWAP, ROW_WORDS
};

enum compact_mode {
    PLAY = 1, WIDE = 2, END_IRQ = 4, FILTER = 8, INTERPOLATE = 16, PING = 32, LOOP = 64
};

enum compact_ramp { ENABLE = 1, DOWN = 2, REPEAT = 4, BOUNCE = 8, RAMP_IRQ = 16 };
enum compact_swap { ONCE = 1, RESTART = 2, SILENCE = 3 };

#define ROW_BASE ((SOUND_RAM_OFFSET + COMPACT_PCM_BYTES - SOUND_STATE_OFFSET) / 4)
#define REVERSE UINT32_C(0x10000)

_Static_assert(COMPACT_PCM_BYTES + 4 * ROW_WORDS * COMPACT_PCM_CHANNELS <= CONS32_SOUND_RAM_BYTES,
               "Compact PCM state fits the sound allocation");

static uint32_t row_index(uint32_t channel)
{
    return ROW_BASE + channel * ROW_WORDS;
}

static void load_row(const uint8_t *state, uint32_t channel, uint32_t *row)
{
    for (uint32_t i = 0; i < ROW_WORDS; i++) {
        row[i] = sound_read(state, row_index(channel) + i);
    }
}

void sound_compact_reset(uint8_t *state)
{
    for (uint32_t i = 0; i < COMPACT_PCM_CHANNELS * ROW_WORDS; i++) {
        sound_write(state, ROW_BASE + i, 0);
    }
}

uint32_t sound_compact_read(const uint8_t *state, uint32_t channel, uint32_t reg)
{
    return sound_read(state, row_index(channel) + (reg == POSITION ? CURRENT : reg));
}

/* START marks the loop start. A one-shot or the lead-in to a loop may begin before it. */
static bool valid_play(const uint32_t *row, uint32_t mode)
{
    return row[CURRENT] <= row[LAST] && (!(mode & LOOP) || row[LAST] >= row[FIRST] + 7) &&
           (!(mode & WIDE) || (row[FIRST] < 0x20000 && row[LAST] < 0x20000));
}

static bool valid_swap(const uint32_t *row, uint32_t swap)
{
    if (swap == 0) {
        return true;
    }
    if (!(row[PCM_MODE] & PLAY) || swap > SILENCE) {
        return false;
    }
    if (swap == SILENCE) {
        return true;
    }
    if ((row[PCM_MODE] & WIDE) && (row[NEXT_FIRST] >= 0x20000 || row[NEXT_LAST] >= 0x20000)) {
        return false;
    }
    return row[NEXT_POS] <= row[NEXT_LAST] &&
           (swap == ONCE || (row[NEXT_POS] <= row[NEXT_FIRST] && row[NEXT_LAST] >= row[NEXT_FIRST] + 7));
}

static bool valid_ramp(uint32_t ramp)
{
    return (ramp & 255) < ((ramp >> 8) & 255) && ((ramp >> 16) & 255) != 0;
}

static bool writable(const uint32_t *row, uint32_t reg, uint32_t value)
{
    switch (reg) {
    case FIRST:
    case LAST:
    case CURRENT:
        return !(row[PCM_MODE] & PLAY) && value < COMPACT_PCM_BYTES;
    case RATE:
        return value <= 0x80000;
    case VOLUME:
    case PAN:
        return value <= 255;
    case PCM_MODE:
        return value <= 127 && (!(value & PLAY) || valid_play(row, value));
    case RAMP:
        return true;
    case RCTL:
        return value <= 31 && (!(value & ENABLE) || valid_ramp(row[RAMP]));
    case NEXT_FIRST:
    case NEXT_LAST:
    case NEXT_POS:
        return !row[SWAP] && value < COMPACT_PCM_BYTES;
    case SWAP:
        return valid_swap(row, value);
    default:
        return false;
    }
}

bool sound_compact_write(uint8_t *state, uint32_t channel, uint32_t reg, uint32_t value)
{
    uint32_t row[ROW_WORDS];
    load_row(state, channel, row);
    if (!writable(row, reg, value)) {
        return false;
    }
    uint32_t base = row_index(channel);
    if (reg == CURRENT || (reg == PCM_MODE && (value & PLAY))) {
        sound_write(state, base + PHASE, 0);
    }
    if (reg == PCM_MODE) {
        sound_write(state, base + SWAP, 0);
    }
    if (reg == VOLUME || reg == RAMP) {
        sound_write(state, base + RCTL, row[RCTL] & ~1u);
    }
    if (reg == RCTL) {
        sound_write(state, base + DIVIDER, row[RAMP] >> 24);
        if (value & ENABLE) {
            uint32_t gain = value & DOWN ? row[RAMP] >> 8 : row[RAMP];
            sound_write(state, base + VOLUME, gain & 255);
        }
    }
    sound_write(state, base + reg, value);
    return true;
}

bool sound_compact_valid(const uint8_t *state)
{
    if (sound_read(state, SOUND_RAMP_STATUS) > 0xfffu) {
        return false;
    }
    for (uint32_t word = SOUND_CHANNEL_BASE; word < SOUND_VOICE_BASE; word++) {
        if (sound_read(state, word)) {
            return false;
        }
    }
    for (uint32_t channel = 0; channel < COMPACT_PCM_CHANNELS; channel++) {
        uint32_t row[ROW_WORDS];
        load_row(state, channel, row);
        if (row[FIRST] >= COMPACT_PCM_BYTES || row[LAST] >= COMPACT_PCM_BYTES ||
            row[CURRENT] >= COMPACT_PCM_BYTES || row[NEXT_FIRST] >= COMPACT_PCM_BYTES ||
            row[NEXT_LAST] >= COMPACT_PCM_BYTES || row[NEXT_POS] >= COMPACT_PCM_BYTES ||
            row[DIVIDER] > 255 || row[POSITION] || row[PHASE] > 0x1ffff ||
            !writable(row, RATE, row[RATE]) || !writable(row, VOLUME, row[VOLUME]) ||
            !writable(row, PAN, row[PAN]) || !writable(row, PCM_MODE, row[PCM_MODE]) ||
            !writable(row, RCTL, row[RCTL]) || !valid_swap(row, row[SWAP])) {
            return false;
        }
        if ((row[PCM_MODE] & PLAY) && (row[PHASE] & REVERSE) &&
            ((row[PCM_MODE] & (LOOP | PING)) != (LOOP | PING) || row[CURRENT] < row[FIRST])) {
            return false;
        }
    }
    return true;
}

static int32_t point(const uint8_t *state, uint32_t index, bool wide)
{
    uint32_t address = wide ? index * 2 : index;
    uint32_t sample = sound_sram_byte(state, address);
    if (wide) {
        return sound_signed_i16(sample | (uint32_t)sound_sram_byte(state, address + 1) << 8);
    }
    return sound_signed_i16(sample << 8);
}

static bool replacing(uint32_t swap)
{
    return swap == ONCE || swap == RESTART;
}

static uint32_t neighbour(const uint32_t *row)
{
    if (row[CURRENT] < row[LAST]) {
        return row[CURRENT] + 1;
    }
    if (row[SWAP]) {
        return replacing(row[SWAP]) ? row[NEXT_POS] : row[LAST];
    }
    return (row[PCM_MODE] & (LOOP | PING)) == LOOP ? row[FIRST] : row[LAST];
}

static void mix_point(const uint8_t *state, const uint32_t *row, SoundMix *mix)
{
    bool wide = row[PCM_MODE] & WIDE;
    int32_t sample = point(state, row[CURRENT], wide);
    uint32_t fraction = row[PHASE] & 0xffffu;
    if ((row[PCM_MODE] & INTERPOLATE) && fraction) {
        int32_t delta = point(state, neighbour(row), wide) - sample;
        sample += sound_asr((int64_t)delta * fraction, 16);
    }
    int32_t level = sound_asr(sample * (int32_t)row[VOLUME], 8);
    sound_mix_add(mix, level, row[PAN], (row[PCM_MODE] & FILTER) != 0);
}

static bool advance_ramp(uint32_t *row)
{
    uint32_t control = row[RCTL];
    if (!(control & ENABLE)) {
        return false;
    }
    if (row[DIVIDER]) {
        row[DIVIDER]--;
        return false;
    }
    row[DIVIDER] = row[RAMP] >> 24;
    uint32_t bottom = row[RAMP] & 255;
    uint32_t top = (row[RAMP] >> 8) & 255;
    uint32_t delta = (row[RAMP] >> 16) & 255;
    bool down = control & DOWN;
    uint32_t limit = down ? bottom : top;
    if (row[VOLUME] == limit) {
        row[VOLUME] = down ? top : bottom;
        return false;
    }
    if (down ? row[VOLUME] > limit + delta : row[VOLUME] + delta < limit) {
        row[VOLUME] = down ? row[VOLUME] - delta : row[VOLUME] + delta;
        return false;
    }
    row[VOLUME] = limit;
    if (!(control & REPEAT)) {
        row[RCTL] &= ~1u;
    } else if (control & BOUNCE) {
        row[RCTL] ^= DOWN;
    }
    return (control & RAMP_IRQ) != 0;
}

/* As in gus12 SPAN/REBASE, a step of at most eight points can reflect twice
 * on a minimum-length loop. Preserve fractional overshoot across the boundary. */
static void rebase(uint32_t *row, uint32_t excess, uint32_t fraction, bool reverse)
{
    uint32_t swap = row[SWAP];
    bool loop = swap ? swap == RESTART : (row[PCM_MODE] & LOOP) != 0;
    uint32_t start = replacing(swap) ? row[NEXT_POS] : row[FIRST];
    if (replacing(swap)) {
        row[FIRST] = row[NEXT_FIRST];
        row[LAST] = row[NEXT_LAST];
    }
    uint32_t span = row[LAST] - start;
    bool reflect = loop && (row[PCM_MODE] & PING);
    bool twice = reflect && excess >= span;
    bool backward = reflect && ((!swap && !reverse) != twice);
    bool play = loop || (swap == ONCE && excess <= span);
    if (twice) {
        excess -= span;
    }
    uint32_t pos = backward ? row[LAST] - excess - (fraction != 0) : start + excess;
    row[CURRENT] = play ? pos : row[LAST];
    row[SWAP] = 0;
    row[PCM_MODE] = (row[PCM_MODE] & ~(uint32_t)(LOOP | PLAY)) | (loop ? LOOP : 0) | (play ? PLAY : 0);
    if (reverse != backward) {
        fraction = (0u - fraction) & 0xffffu;
    }
    row[PHASE] = play ? fraction | (backward ? REVERSE : 0) : 0;
}

static bool advance_position(uint32_t *row)
{
    bool reverse = row[PHASE] & REVERSE;
    bool ping = (row[PCM_MODE] & (LOOP | PING)) == (LOOP | PING);
    int64_t cursor = (int64_t)row[CURRENT] * 65536 + (row[PHASE] & 0xffffu);
    cursor += reverse ? -(int64_t)row[RATE] : (int64_t)row[RATE];
    int32_t index = sound_asr(cursor, 16);
    uint32_t fraction = (uint32_t)cursor & 0xffffu;
    int32_t excess = reverse ? (int32_t)row[FIRST] - index - (fraction != 0)
                             : index - (int32_t)row[LAST] - !ping;
    if (excess < 0 || !row[RATE]) {
        row[CURRENT] = (uint32_t)index;
        row[PHASE] = fraction | (reverse ? REVERSE : 0);
        return false;
    }
    rebase(row, (uint32_t)excess, fraction, reverse);
    return (row[PCM_MODE] & END_IRQ) != 0;
}

void sound_compact_frame(uint8_t *state, SoundMix *mix)
{
    uint32_t ended = 0;
    uint32_t ramped = 0;
    for (uint32_t channel = 0; channel < COMPACT_PCM_CHANNELS; channel++) {
        if (!(sound_compact_read(state, channel, PCM_MODE) & PLAY)) {
            continue;
        }
        uint32_t row[ROW_WORDS];
        load_row(state, channel, row);
        mix_point(state, row, mix);
        if (advance_position(row)) {
            ended |= 1u << channel;
        }
        if (advance_ramp(row)) {
            ramped |= 1u << channel;
        }
        for (uint32_t i = 0; i < ROW_WORDS; i++) {
            sound_write(state, row_index(channel) + i, row[i]);
        }
    }
    if (ended || ramped) {
        sound_write(state, SOUND_STATUS, sound_read(state, SOUND_STATUS) | ended);
        sound_write(state, SOUND_RAMP_STATUS, sound_read(state, SOUND_RAMP_STATUS) | ramped);
        irq_raise(state, IRQ_SOUND);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
