// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sound_test.h"

#include "sound_dsp.h"
#include "tick_window.h"

#include <stdio.h>
#include <stdlib.h>

#define RAMP_STATUS (SOUND_BASE + 0x1cu)
#define ID (SOUND_BASE + 0x600u)
#define CMD (SOUND_BASE + 0x604u)
#define STATUS (SOUND_BASE + 0x608u)
#define GENERATION (SOUND_BASE + 0x60cu)
#define SHAPE (SOUND_BASE + 0x610u)
#define IMAGE (SOUND_BASE + 0x614u)
#define PARAM (SOUND_BASE + 0x618u)
#define COUNTS (SOUND_BASE + 0x61cu)
#define COST (SOUND_BASE + 0x620u)
#define FAULT (SOUND_BASE + 0x624u)
#define FRAME (SOUND_BASE + 0x628u)
#define PATCH (SOUND_BASE + 0x62cu)
#define OP(n, d, x, y) (((uint32_t)(n) << 26) | ((d) << 23) | ((x) << 20) | ((y) << 17))
#define LIT(d, value) (OP(1,d,0,0) | ((uint32_t)(value) & 0x7fffffu))

static void refused(uint8_t *s, uint32_t addr, uint32_t data, uint32_t reason)
{
    uint64_t result = cons32_devices_bus_profile(s, CONS32_BUS_WRITE, addr, data, 15,
                                                 CONS32_BUS_PROFILE_V5_1);
    assert(result == (CONS32_BUS_READY | CONS32_BUS_REFUSED |
                      (uint64_t)reason << CONS32_BUS_REFUSAL_SHIFT));
}

static void discovery(uint8_t *s)
{
    uint32_t value;
    set_word(s, RAMP_STATUS, 0x44535000);
    set_word(s, RAMP_STATUS, 0xba5e1000);
    assert(cons32_sound_peek(s, 0x1c, &value) && !value);
    expect_word(s, RAMP_STATUS, 0x44531000);
    expect_word(s, RAMP_STATUS, 0);
    expect_word(s, ID, 0x44535002);
    set_word(s, RAMP_STATUS, 0x44535000);
    expect_word(s, MASTER_VOLUME, 65535);
    set_word(s, RAMP_STATUS, 0xba5e1000);
    expect_word(s, RAMP_STATUS, 0);
    assert(!cons32_sound_peek(s, 0x604, &value));
    assert(read_word(s, SOUND_BASE + 0x630) == FAILURE);
    refused(s, ID, 0, CONS32_REFUSAL_DIRECTION);
    refused(s, CMD, 0, CONS32_REFUSAL_VALUE);
    refused(s, CMD, 4, CONS32_REFUSAL_BUSY);
    expect_word(s, STATUS, 0);
}

static void upload(uint8_t *s, uint32_t layout, const uint32_t *code, uint32_t n)
{
    cons32_devices_reset(s, CONS32_RAM_BYTES);
    set_word(s, MASTER_VOLUME, 0x8080);
    set_word(s, CMD, 1);
    refused(s, VOICE(0), 0, CONS32_REFUSAL_BUSY);
    expect_frame(s, 0, 0);
    expect_word(s, STATUS, 0x10001);
    set_word(s, CMD, 2);
    refused(s, SHAPE, 0x1f28, CONS32_REFUSAL_VALUE);
    refused(s, SHAPE, 0x81011f27, CONS32_REFUSAL_VALUE);
    refused(s, PATCH, 1, CONS32_REFUSAL_BUSY);
    set_word(s, SHAPE, layout);
    set_word(s, PATCH, 0x20261215);
    refused(s, CMD, 3, CONS32_REFUSAL_VALUE);
    uint32_t words = layout >> 31 ? 8960 : 1024;
    for (uint32_t i = 0; i < words; i++) {
        uint32_t value = i < n ? code[i] : 0;
        if (layout == 0x8000030c) {
            if (i == 512) {
                value = 4000;
            }
            if (i == 768 + 8191) {
                value = (uint32_t)-1001;
            }
            if (i == 768 + 7680) {
                value = 1000;
            }
        }
        set_word(s, IMAGE, value);
    }
    expect_word(s, COUNTS, words);
    refused(s, IMAGE, 0, CONS32_REFUSAL_VALUE);
    set_word(s, CMD, 3);
    expect_frame(s, 0, 0);
    expect_word(s, STATUS, 0x30009);
    expect_word(s, GENERATION, 1);
    set_word(s, CMD, 4);
    expect_frame(s, 0, 0);
    uint32_t ticks = layout & 0x7f000000 ? 24 : 1;
    for (uint32_t i = 0; i < ticks; i++) {
        expect_word(s, STATUS, 0x3001b);
        expect_frame(s, 0, 0);
    }
    expect_word(s, STATUS, 0x4000c);
    assert(cons32_devices_valid(s));
}

static void arithmetic(uint8_t *s)
{
    /* Same vectors as the RTL suite. Dry output reaches the GUS one tick
     * after issue and the host one tick later. Master scales by 128/256. */
    const uint32_t wide[] = {
        LIT(1,-16384), OP(30,2,1,0)|15, OP(20,0,2,0),
        LIT(3,1<<20), OP(4,0,3,0), OP(28,0,0,0), OP(29,0,0,0), OP(27,4,0,0), OP(21,0,4,0),
        OP(25,0,3,3), OP(26,0,3,3), OP(27,5,0,0)|1, OP(22,0,5,0)
    };
    upload(s, 0x8000030c, wide, 13);
    expect_frame(s, 0, 0);
    expect_frame(s, 0, 1000);
    expect_word(s, COST, 52u * 65537);
    uint32_t negative[] = {LIT(1,-1200000), LIT(2,12345), OP(25,0,1,2), OP(27,3,0,0), OP(20,0,3,0)};
    upload(s, 0x80000304, negative, 5);
    expect_frame(s, 0, 0);
    expect_frame(s, -7064, 0);
    uint32_t max[] = {LIT(1,-123), OP(20,0,1,0)};
    upload(s, 0x1f27, max, 2);
    device_advance_quiet(s, device_quiet_edges(s));
    expect_frame(s, 0, 0);
    expect_frame(s, -1968, 0);
    expect_word(s, COST, 1280u * 65537);
}

static void batches(uint8_t *s)
{
    uint32_t code[] = {OP(2,1,0,0), OP(20,0,1,0)};
    upload(s, 0x0301, code, 2);
    for (uint32_t i = 1; i <= 32; i++) {
        set_word(s, PARAM, i);
    }
    refused(s, PARAM, 4, CONS32_REFUSAL_FULL);
    /* This APPLY coincides with a tick. The edit belongs to the next tick. */
    device_advance_quiet(s, device_quiet_edges(s));
    assert(device_quiet_edges(s) == 0);
    set_word(s, CMD, 5);
    expect_frame(s, 0, 0);
    expect_word(s, STATUS, 0x4003c);
    refused(s, PARAM, 3, CONS32_REFUSAL_BUSY);
    expect_frame(s, 0, 0);
    expect_word(s, STATUS, 0x5000c);
    expect_frame(s, 0, 0);
    expect_frame(s, 16, 0);
    set_word(s, CMD, 6);
    expect_frame(s, 16, 0);
    expect_frame(s, 0, 0);
    set_word(s, CMD, 7);
    expect_frame(s, 0, 0);
    expect_word(s, STATUS, 0x70008);
    expect_word(s, GENERATION, 1);
    expect_word(s, PATCH, 0x20261215);
    set_word(s, CMD, 1);
    expect_frame(s, 0, 0);
    set_word(s, CMD, 8);
    expect_word(s, GENERATION, 0);
    expect_word(s, COUNTS, 0);
    expect_word(s, SHAPE, 0);
    expect_word(s, PATCH, 0);
}

static void effects(uint8_t *s)
{
    uint32_t seq[] = {
        OP(31,1,0,0), OP(20,0,1,0),
        LIT(1,321),0,0,0, OP(4,0,1,0),0,0,0,
        OP(34,1,0,0), OP(32,2,0,0)|32766,0,0,
        OP(33,0,1,0), OP(21,0,2,0),0,0,
        OP(20,0,1,0),0,0,0
    };
    upload(s, 0x83020301, seq, 22);
    expect_frame(s, 0, 0);
    expect_frame(s, 642, 0);
    expect_frame(s, 642, 642);
    expect_word(s, COST, 28u * 65537);
    uint32_t body[424] = {0};
    body[232] = LIT(1,2345);
    body[236] = OP(4,0,1,0)|1;
    body[0] = OP(31,2,0,0)|1;
    body[119] = OP(20,0,2,0);
    body[243] = OP(34,3,0,0);
    body[423] = OP(21,0,3,0);
    upload(s, 0xae1e0777, body, 424);
    expect_frame(s, 0, 0);
    expect_frame(s, 0, 9380);
    expect_word(s, COST, 1264u * 65537);
    sound_write(s, SOUND_ACCUMULATOR, SOUND_CLOCK_RATE - CONS32_SAMPLE_RATE);
    expect_frame(s, 0, 9380);
    expect_frame(s, 0, 0);
    expect_word(s, FAULT, 3);
    body[423] = OP(3,0,0,0);
    upload(s, 0xae1e0777, body, 424);
    expect_frame(s, 0, 0);
    expect_word(s, FAULT, (1u << 21) | (3u << 16) | (167u << 8) | 2);
}

static void isolation(uint8_t *s)
{
    uint32_t bad[] = {LIT(1,1024), OP(20,0,1,0), OP(25,0,1,1)};
    upload(s, 0x0302, bad, 3);
    set_word(s, SRAM_DATA, 0x40004000);
    set_word(s, CHANNEL(11) + CH_LENGTH, 1);
    set_word(s, CHANNEL(11) + CH_VOLUME, 128);
    set_word(s, CHANNEL(11) + CH_CONTROL, CH_PLAY | CH_PCM16);
    set_word(s, PARAM, 1000);
    set_word(s, CMD, 5);
    expect_frame(s, 0, 0);
    expect_word(s, STATUS, 0x5000d);
    expect_word(s, FAULT, 0x201);
    expect_frame(s, 4080, 0);
    cons32_devices_reset(s, CONS32_RAM_BYTES);
    expect_word(s, FRAME, 0);
    expect_word(s, GENERATION, 0);
    expect_word(s, STATUS, 0);
    expect_word(s, FAULT, 0);
    assert(cons32_devices_valid(s));
}

int main(void)
{
    uint32_t bytes = cons32_devices_bytes(CONS32_GRAPHICS_COMPACT, 65536, 16384, 32768, 16777216);
    uint8_t *s = calloc(bytes, 1);
    assert(s && cons32_devices_configure(s, bytes, CONS32_GRAPHICS_COMPACT,
                                          65536, 16384, 32768, 16777216) == bytes);
    cons32_devices_reset(s, CONS32_RAM_BYTES);
    discovery(s);
    arithmetic(s);
    batches(s);
    effects(s);
    isolation(s);
    free(s);
    puts("PASS MiSTer DSP, discovery, both payloads, schedules, deadlines, PCM isolation");
}
