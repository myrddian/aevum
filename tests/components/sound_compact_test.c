/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "sound_test.h"

#include <stdlib.h>

#define RAMP_STATUS (SOUND_BASE + 0x1c)

enum compact_reg {
    FIRST = 0, LAST = 4, CURRENT = 8, RAMP = 0x24, RCTL = 0x28, PHASE = 0x2c,
    NEXT_FIRST = 0x30, NEXT_LAST = 0x34, NEXT_POS = 0x38, SWAP = 0x3c
};

enum compact_bits { INTERPOLATE = 16, PING = 32, LOOP = 64 };

static void refused(uint8_t *state, uint32_t address, uint32_t data, uint32_t lanes, uint64_t why)
{
    uint64_t result = cons32_devices_bus_profile(state, CONS32_BUS_WRITE, address, data, lanes,
                                                  CONS32_BUS_PROFILE_V5_1);
    assert(result == (CONS32_BUS_READY | CONS32_BUS_REFUSED | (why << CONS32_BUS_REFUSAL_SHIFT)));
}

static void compact_port(uint8_t *state)
{
    uint32_t value;
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    set_word(state, SRAM_ADDR, 0x3ffffc);
    set_word(state, SRAM_DATA, 0x12342000);
    expect_word(state, SRAM_ADDR, 0);
    set_word(state, SRAM_ADDR, 0x3fffc);
    set_word(state, SRAM_DATA, 0x87654321);
    expect_word(state, SRAM_ADDR, 0x40000);
    set_word(state, SRAM_ADDR, 0x3ffffc);
    expect_word(state, SRAM_DATA, 0x12342000);
    expect_word(state, SRAM_ADDR, 0);
    refused(state, SRAM_ADDR, 0x400000, 15, CONS32_REFUSAL_VALUE);
    refused(state, SRAM_ADDR, 2, 15, CONS32_REFUSAL_VALUE);
    refused(state, SRAM_DATA, 42, 3, CONS32_REFUSAL_WIDTH);
    expect_word(state, SRAM_ADDR, 0);
    set_word(state, SRAM_ADDR, 0x3ffffc);
    assert(cons32_sound_peek(state, 4, &value) && value == 0x12342000);
    expect_word(state, SRAM_ADDR, 0x3ffffc);
    expect_word(state, SRAM_DATA, 0x12342000);
    expect_word(state, SRAM_ADDR, 0);
    uint32_t ch = CHANNEL(11);
    assert(read_word(state, ch + 12) == FAILURE);
    assert(!cons32_sound_peek(state, ch + 12 - SOUND_BASE, &value));
    refused(state, ch + 12, 0, 1, CONS32_REFUSAL_WIDTH);
    refused(state, ch + PHASE, 0, 15, CONS32_REFUSAL_DIRECTION);
    refused(state, ch + CH_POSITION, 0, 15, CONS32_REFUSAL_DIRECTION);
    refused(state, ch + CH_RATE, 0x80001, 15, CONS32_REFUSAL_VALUE);
    refused(state, ch + CH_CONTROL, LOOP | CH_PLAY, 15, CONS32_REFUSAL_VALUE);
    refused(state, ch + SWAP, 3, 15, CONS32_REFUSAL_VALUE);
    set_word(state, ch + LAST, 0x200000);
    refused(state, ch + CH_CONTROL, CH_PCM16 | CH_PLAY, 15, CONS32_REFUSAL_VALUE);
    set_word(state, VOICE(7) + V_FREQ, 0xffffff);
    expect_word(state, VOICE(7) + V_FREQ, 0xffffff);
    refused(state, VOICE(7) + V_ENV, 1, 15, CONS32_REFUSAL_DIRECTION);
    assert(cons32_devices_valid(state));
}

static void compact_playback(uint8_t *state)
{
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    uint32_t ch = CHANNEL(11);
    expect_word(state, ch + LAST, 0);
    set_word(state, IRQ_ENABLE_REG, SOUND_IRQ);
    set_word(state, MASTER_VOLUME, 0x8080);
    set_word(state, SRAM_ADDR, 0x3ffffc);
    set_word(state, SRAM_DATA, 0xc0004000);
    set_word(state, ch + FIRST, 0x1ffffe);
    set_word(state, ch + CURRENT, 0x1ffffe);
    set_word(state, ch + LAST, 0x1fffff);
    set_word(state, ch + CH_RATE, 0x8000);
    set_word(state, ch + CH_VOLUME, 128);
    set_word(state, ch + CH_CONTROL, CH_PLAY | CH_PCM16 | CH_IRQ | INTERPOLATE);
    refused(state, ch + CURRENT, 1, 15, CONS32_REFUSAL_VALUE);
    expect_frame(state, 0, 0);
    expect_word(state, ch + PHASE, 0x8000);
    expect_frame(state, 4080, 0);
    expect_word(state, ch + CH_POSITION, 0x1fffff);
    expect_word(state, ch + CURRENT, 0x1fffff);
    expect_frame(state, 0, 0);
    assert(!cons32_devices_irq(state));
    expect_frame(state, -4080, 0);
    expect_word(state, ch + CH_CONTROL, CH_PCM16 | CH_IRQ | INTERPOLATE);
    expect_word(state, SOUND_STATUS_REG, 0x800);
    assert(cons32_devices_irq(state));
    set_word(state, IRQ_ACK_REG, SOUND_IRQ);
    expect_frame(state, -4080, 0);
    assert(!cons32_devices_irq(state));
    expect_word(state, SOUND_STATUS_REG, 0x800);
    set_word(state, SOUND_STATUS_REG, 0x800);
    expect_word(state, SOUND_STATUS_REG, 0);
    expect_frame(state, 0, 0);
    assert(cons32_devices_valid(state));
}

static void compact_boundaries(uint8_t *state)
{
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    uint32_t ch = CHANNEL(0);
    set_word(state, ch + LAST, 7);
    set_word(state, ch + CURRENT, 6);
    set_word(state, ch + CH_RATE, 0x18000);
    set_word(state, ch + CH_CONTROL, CH_PLAY | PING | LOOP);
    tick_frames(state, 0, 1);
    expect_word(state, ch + CURRENT, 6);
    expect_word(state, ch + PHASE, 0x18000);
    set_word(state, ch + CH_RATE, 0x80000);
    tick_frames(state, 1, 1);
    expect_word(state, ch + CURRENT, 1);
    expect_word(state, ch + PHASE, 0x8000);
    set_word(state, ch + NEXT_FIRST, 20);
    set_word(state, ch + NEXT_LAST, 27);
    set_word(state, ch + NEXT_POS, 21);
    refused(state, ch + SWAP, 2, 15, CONS32_REFUSAL_VALUE);
    set_word(state, ch + NEXT_POS, 16);
    set_word(state, ch + SWAP, 2);
    refused(state, ch + NEXT_LAST, 42, 15, CONS32_REFUSAL_VALUE);
    tick_frames(state, 2, 1);
    expect_word(state, ch + CURRENT, 18);
    expect_word(state, ch + FIRST, 20);
    expect_word(state, ch + LAST, 27);
    expect_word(state, ch + SWAP, 0);
    set_word(state, ch + SWAP, 3);
    tick_frames(state, 3, 2);
    expect_word(state, ch + CURRENT, 27);
    expect_word(state, ch + CH_CONTROL, PING);
    assert(cons32_devices_valid(state));
}

static void compact_ramp(uint8_t *state)
{
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    uint32_t ch = CHANNEL(8);
    refused(state, ch + RCTL, 1, 15, CONS32_REFUSAL_VALUE);
    set_word(state, ch + CH_CONTROL, CH_PLAY);
    set_word(state, ch + RAMP, 0x01050c04);
    set_word(state, ch + RCTL, 29);
    tick_frames(state, 0, 1);
    expect_word(state, ch + CH_VOLUME, 4);
    tick_frames(state, 1, 1);
    expect_word(state, ch + CH_VOLUME, 9);
    tick_frames(state, 2, 2);
    expect_word(state, ch + CH_VOLUME, 12);
    expect_word(state, ch + RCTL, 31);
    expect_word(state, RAMP_STATUS, 0x100);
    expect_word(state, IRQ_PENDING_REG, SOUND_IRQ);
    set_word(state, RAMP_STATUS, 0x100);
    expect_word(state, RAMP_STATUS, 0);
    tick_frames(state, 4, 2);
    expect_word(state, ch + CH_VOLUME, 7);
    set_word(state, ch + CH_VOLUME, 100);
    expect_word(state, ch + RCTL, 30);
    assert(cons32_devices_valid(state));
}

static void program_mixer(uint8_t *state)
{
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    for (uint32_t i = 0; i < 256; i++) {
        set_word(state, SRAM_DATA, UINT32_C(0xac128679) + UINT32_C(0x734398bd) * i);
    }
    set_word(state, MASTER_VOLUME, 0xc6a5);
    set_word(state, FILTER_CUTOFF, 123);
    set_word(state, FILTER_RESONANCE, 7);
    set_word(state, FILTER_MODE, 5);
    for (uint32_t i = 0; i < 8; i++) {
        uint32_t synth = VOICE(i);
        set_word(state, synth + V_FREQ, 0x1efaa + i * 0x100);
        set_word(state, synth + V_PULSE_WIDTH, 0x280);
        set_word(state, synth + V_CONTROL, V_GATE | (16u << (i % 4)));
        set_word(state, synth + V_SUSTAIN_RELEASE, 240);
        set_word(state, synth + V_VOLUME, 45);
        set_word(state, synth + V_PAN, 255 - i * 32);
        set_word(state, synth + V_ROUTE, i % 2);
    }
    /* DSP revision 2 adds a synth pipeline tick. Prime those voices before
     * launching PCM to retain the exact build 51 mixed-output oracle below. */
    expect_frame(state, 0, 0);
    for (uint32_t i = 0; i < 12; i++) {
        uint32_t ch = CHANNEL(i);
        uint32_t mode = CH_PLAY | CH_IRQ | INTERPOLATE | LOOP;
        mode |= i % 2 ? CH_PCM16 : 0;
        mode |= i % 3 == 1 ? CH_FILTER : i % 3 == 2 ? PING : 0;
        set_word(state, ch + FIRST, 8 * i);
        set_word(state, ch + LAST, 8 * i + 11);
        set_word(state, ch + CURRENT, 8 * i);
        set_word(state, ch + CH_RATE, 0x6c19 * i + 0x11111);
        set_word(state, ch + CH_VOLUME, 12 + 7 * i);
        set_word(state, ch + CH_PAN, 22 * i);
        set_word(state, ch + CH_CONTROL, mode);
        if (i == 2 || i == 11) {
            set_word(state, ch + RAMP, 0x02054010);
            set_word(state, ch + RCTL, 29);
        }
        if (i == 3 || i == 6 || i == 9) {
            set_word(state, ch + NEXT_FIRST, 136);
            set_word(state, ch + NEXT_LAST, 144);
            set_word(state, ch + NEXT_POS, 120);
            set_word(state, ch + SWAP, i / 3);
        }
    }
}

/* Verilated fpga/sound/compact/cons32_audio_endpoint.sv with aux_word i returning
 * 0xac128679 + 0x734398bd * i. Capture outputs 300 clocks after each tick, when
 * every row has retired. Hash each signed output as a sign-extended 32-bit word. */
static void compact_mix_trace(uint8_t *state)
{
    program_mixer(state);
    uint32_t hash = UINT32_C(2166136261);
    for (uint32_t i = 0; i < 512; i++) {
        StereoFrame sample = next_frame(state);
        uint32_t phase = (uint32_t)read_word(state, CHANNEL(11) + PHASE);
        uint32_t words[] = {
            (uint32_t)sample.left, (uint32_t)sample.right,
            (uint32_t)read_word(state, SOUND_STATUS_REG), (uint32_t)read_word(state, RAMP_STATUS),
            (uint32_t)read_word(state, CHANNEL(11) + CURRENT), phase & 0xffffu, phase >> 16,
            (uint32_t)read_word(state, CHANNEL(11) + CH_VOLUME),
        };
        for (uint32_t j = 0; j < sizeof(words) / sizeof(words[0]); j++) {
            hash = (hash ^ words[j]) * UINT32_C(16777619);
        }
    }
    assert(hash == UINT32_C(0xa7288209));
    assert(cons32_devices_valid(state));
}

void test_sound_compact(void)
{
    uint32_t bytes = cons32_devices_bytes(CONS32_GRAPHICS_COMPACT, 0x10000, 0x4000, 0x8000, 0x1000000);
    assert(bytes != 0);
    uint8_t *state = calloc(bytes, 1);
    assert(state != NULL);
    assert(cons32_devices_configure(state, bytes, CONS32_GRAPHICS_COMPACT, 0x10000, 0x4000,
                                    0x8000, 0x1000000) == bytes);
    compact_port(state);
    compact_playback(state);
    compact_boundaries(state);
    compact_ramp(state);
    compact_mix_trace(state);
    free(state);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
