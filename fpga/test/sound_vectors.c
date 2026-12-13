// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "sound_internal.h"

#include <inttypes.h>
#include <stdio.h>

static uint8_t devices[CONS32_DEVICE_BYTES];
static unsigned clocks;
static uint8_t ram[1u << 15];
static unsigned waited;
static const uint32_t sound = CONS32_SOUND_BASE;
static const uint32_t irq = UINT32_C(0xf005a000);

static void tick(unsigned cmd, uint32_t address, uint32_t value, unsigned lanes)
{
    uint64_t reply = 0;
    if (address < sizeof(ram)) {
        reply = cons32_memory_cycle(ram, NULL, sizeof(ram), cmd, address, value, lanes, waited);
        waited = !(reply & CONS32_BUS_READY);
    } else if (cmd) {
        reply = cons32_devices_bus_v8(devices, cmd, address, value, lanes, false);
    }
    sound_tick_ingress(devices, 0);
    int16_t samples[2] = {0, 0};
    unsigned frame = cons32_audio_read(devices, samples, 1);
    uint32_t stereo = (uint16_t)samples[0] | ((uint32_t)(uint16_t)samples[1] << 16);
    printf("%x %08x %08x %x %011" PRIx64 " %x %x %08x\n", cmd, address, value, lanes,
           reply, cons32_devices_irq(devices), frame, stereo);
    clocks++;
}

static void idle(void)
{
    tick(0, sound, 0, 15);
}

static void put(unsigned offset, uint32_t data)
{
    tick(2, sound + offset, data, 15);
    idle();
}

static void configure(void)
{
    for (unsigned n = 0; n < 8; n++) {
        unsigned channel = 0x100 + 64 * n;
        unsigned voice = 0x400 + 64 * n;
        put(channel, 32 * n);
        put(channel + 4, 16);
        put(channel + 12, n ? 8 : 0);
        put(channel + 16, 0x10000 + 3571 * n);
        put(channel + 20, 51 + n);
        put(channel + 24, 36 * n);
        put(channel + 28, 5 + (n & 1) * 2 + (n & 2) * 4);
        put(voice, 0x150001 + n * 21319);
        put(voice + 4, 0x780 + n);
        put(voice + 24, 35 * n);
        put(voice + 20, 63 + n);
        put(voice + 16, 0xf0);
        put(voice + 8, (16u << (n % 4)) | 1 | (n & 6));
    }
    tick(2, irq + 4, 32, 15);
    put(16, 1139);
    put(20, 8);
    put(24, 3);
}

static void before_frame(void)
{
    while (((uint64_t)(clocks + 1) * 441) % 160000 >= 441) {
        idle();
    }
}

static void irq_boundary(void)
{
    put(0x11c, 0);
    put(0x104, 1);
    put(0x10c, 0);
    put(0x110, 0x10000);
    before_frame();
    tick(2, sound + 0x11c, 5, 15);
    tick(1, irq, 0, 15);
    tick(2, irq + 8, 32, 15);
    tick(1, irq, 0, 15);
    put(0x11c, 5);
    before_frame();
    tick(2, irq + 8, 32, 15);
    tick(1, irq, 0, 15);
    tick(1, sound + 12, 0, 15);
}

static void shared_pcm_edges(void)
{
    for (unsigned turn = 0; turn < 16; turn++) {
        before_frame();
        idle();
        for (unsigned i = 0; i < 8; i++) {
            unsigned base = 0x100 + 64 * i;
            put(base + 28, 0);
            put(base, 16 * i);
            put(base + 4, 1);
            put(base + 8, 0);
            put(base + 12, 0);
            put(base + 16, 0x7c123);
            put(base + 28, 7);
            /* Stage a valid or misaligned 16-bit replacement on every lane. */
            put(base, 32 * i + (i & 1));
            put(base + 4, 9);
        }
        put(12, 255);
        tick(2, irq + 8, 32, 15);
        unsigned selected = 0x100 + 64 * (turn % 8);
        before_frame();
        /* The addressed lane either restarts or changes rate on the shared end edge. */
        tick(2, sound + selected + (turn < 8 ? 28 : 16), turn < 8 ? 7 : 0, 15);
        tick(1, sound + selected + 32, 0, 15);
        tick(1, sound + 12, 0, 15);
        for (unsigned i = 0; i < 8; i++) {
            unsigned base = 0x100 + 64 * ((turn + i) % 8);
            tick(2, sound + base + 16, 0x12345 * i, 15);
        }
        for (unsigned i = 0; i < 8; i++) {
            unsigned base = 0x100 + 64 * i;
            tick(1, sound + base, 0, 15);
            tick(1, sound + base + 28, 0, 15);
            tick(1, sound + base + 32, 0, 15);
        }
    }
}

static void frame_writes(void)
{
    put(0x100, 0);
    put(0x104, 16);
    put(0x110, 0);
    put(0x114, 255);
    put(0x11c, 1);
    for (unsigned i = 0; i < 64; i++) {
        put(0, 0);
        before_frame();
        tick(2, sound + 4, UINT32_C(0xa5c31637) * (i + 1), 15);
        tick(2, sound, 0, 15);
        tick(2, sound + 4, UINT32_C(0x741932af) * (i + 1), 15);
    }
}

static void capacity(unsigned bits)
{
    for (unsigned bit = 2; bit < bits; bit++) {
        put(0, 1u << bit);
        put(4, 0x7000 + bit);
    }
    put(0, (1u << bits) - 4);
    put(4, UINT32_C(0x12345678));
    if (bits == 21) {
        tick(1, sound, 0, 15);
        put(4, UINT32_C(0x89abcdef));
    }
    for (unsigned bit = 2; bit < bits; bit++) {
        tick(2, sound, 1u << bit, 15);
        tick(1, sound + 4, 0, 15);
        idle();
        idle();
    }
    tick(2, sound, (1u << bits) - 4, 15);
    tick(1, sound + 4, 0, 15);
    if (bits == 21) {
        tick(1, sound + 4, 0, 15);
    }
}

static void upload(void)
{
    put(0, 0);
    for (unsigned i = 0; i < 1024; i++) {
        put(4, UINT32_C(0x709451ad) * (i + 1));
    }
    put(0, 0);
    for (unsigned i = 0; i < 1024; i++) {
        tick(1, sound + 4, 0, 15);
        idle();
    }
}

static void play(void)
{
    for (unsigned n = 0; n < 50000; n++) {
        unsigned lane = (n / 6) % 8;
        switch (n % 6) {
        case 0:
            tick(1, sound + 0x420 + 64 * lane, 0, 15);
            break;
        case 1:
            tick(1, sound + 0x424 + 64 * lane, 0, 15);
            break;
        case 2:
            tick(1, sound + 0x120 + 64 * lane, 0, 15);
            break;
        case 3:
            tick(1, irq, 0, 15);
            break;
        case 4:
            tick(1, sound + 12, 0, 15);
            break;
        default:
            idle();
            break;
        }
    }
}

int main(int argc, char **argv)
{
    cons32_devices_reset(devices, 1u << 24);
    upload();
    configure();
    play();
    for (unsigned mode = 0; mode < 8; mode++) {
        for (unsigned i = 0; i < 512; i++) {
            unsigned cmd = 1 + ((mode >> (i % 3)) & 1);
            unsigned addr = 4 * (i % 29);
            for (unsigned n = 0; n < 2; n++) {
                tick(cmd, addr, i * 59u, 1 + i % 15);
            }
        }
    }
    for (unsigned i = 0; i < 1024; i++) {
        tick(2, sound, 4 * ((i * 337) % 1024), 15);
        tick(1, sound + 4, 0, 15);
        idle();
        idle();
    }
    for (unsigned i = 0; i < 1024; i++) {
        unsigned word = i % 3 == 0 ? 511 : (i * 337) % 1024;
        tick(2, sound, 4 * word, 15);
        tick(1, sound + 4, 0, 15);
        tick(1, sound + 4, 0, 15);
        idle();
        idle();
    }
    shared_pcm_edges();
    irq_boundary();
    frame_writes();
    for (unsigned i = 0; i < 2048; i++) {
        put(4, UINT32_C(0xea201727) * i);
    }
    capacity(argc == 2 && argv[1][0] == 'f' ? 21 : 14);
    tick(1, sound + 4, 0, 3);
    tick(2, sound + 0x424, 1, 15);
    tick(2, sound + 16, 2048, 15);
    tick(1, sound + 32, 0, 15);
    before_frame();
    idle();
    fprintf(stderr, "%u C model sound edges\n", clocks);
    return ferror(stdout) != 0;
}
