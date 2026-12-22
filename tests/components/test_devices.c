/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "aevum_devices.h"
#include "adapter_test.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#define FRAME UINT32_C(0xf0000000)
#define PALETTE UINT32_C(0xf0050000)
#define INPUT UINT32_C(0xf0051000)
#define TIMERS UINT32_C(0xf0052000)
#define MAIL UINT32_C(0xf0055000)
#define MODE UINT32_C(0xf0056000)
#define CURSOR UINT32_C(0xf0056004)
#define CURSOR_STYLE UINT32_C(0xf0056008)
#define TEXT UINT32_C(0xf0057000)
#define FONT UINT32_C(0xf0059000)
#define IRQ_PENDING UINT32_C(0xf005a000)
#define IRQ_ENABLE UINT32_C(0xf005a004)
#define IRQ_ACK UINT32_C(0xf005a008)

static void test_video(uint8_t *state)
{
    assert(read_word(state, FRAME) == AEVUM_BUS_READY);
    assert(read_word(state, PALETTE + 4 * 224) == (AEVUM_BUS_READY | 0x00ff0000));
    assert(write_word(state, PALETTE + 4, 0x00abcdef) == AEVUM_BUS_READY);
    assert(read_word(state, PALETTE + 4) == (AEVUM_BUS_READY | 0x00abcdef));
    uint32_t last_word = FRAME + AEVUM_FRAME_BYTES - 4;
    assert(aevum_devices_bus(state, AEVUM_BUS_WRITE, last_word, 0x12345678, 5) ==
           AEVUM_BUS_READY);
    assert(read_word(state, last_word) == (AEVUM_BUS_READY | 0x00340078));
    assert(read_word(state, last_word + 4) == FAILURE);
    assert(write_word(state, FRAME + 1, 0) == FAILURE);
}

static void test_input_and_mail(uint8_t *state)
{
    for (uint32_t i = 0; i < 32; i++) {
        assert(aevum_input_push(state, 0x01010000 | i));
    }
    assert(!aevum_input_push(state, 0xff));
    assert(read_word(state, INPUT) == (AEVUM_BUS_READY | 32));
    assert(read_word(state, INPUT + 8) == (AEVUM_BUS_READY | 1));
    assert(aevum_devices_bus(state, AEVUM_BUS_READ, INPUT + 4, 0, 1) == FAILURE);
    assert(read_word(state, INPUT + 4) == (AEVUM_BUS_READY | 0x01010000));
    assert(aevum_input_push(state, 0x06000001));
    for (uint32_t i = 1; i < 32; i++) {
        assert(read_word(state, INPUT + 4) == (AEVUM_BUS_READY | 0x01010000 | i));
    }
    assert(read_word(state, INPUT + 4) == (AEVUM_BUS_READY | 0x06000001));
    assert(read_word(state, INPUT + 4) == AEVUM_BUS_READY);

    uint32_t word = UINT32_MAX;
    assert(!aevum_mail_receive(state, &word));
    assert(aevum_mail_send(state, 0));
    assert(!aevum_mail_send(state, 77));
    assert(write_word(state, MAIL + 8, 0x12345678) == AEVUM_BUS_READY);
    assert(write_word(state, MAIL + 8, 44) == FAILURE);
    assert(read_word(state, MAIL) == (AEVUM_BUS_READY | 3));
    assert(read_word(state, MAIL + 4) == AEVUM_BUS_READY);
    assert(read_word(state, MAIL) == (AEVUM_BUS_READY | 2));
    assert(aevum_mail_receive(state, &word) && word == 0x12345678);
    assert(read_word(state, MAIL) == AEVUM_BUS_READY);
}

static void test_timers(uint8_t *state)
{
    assert(write_word(state, TIMERS, 2) == AEVUM_BUS_READY);
    assert(write_word(state, TIMERS + 16, 5) == AEVUM_BUS_READY);
    tick(state, 1);
    assert(read_word(state, TIMERS + 4) == (AEVUM_BUS_READY | 1));
    assert(read_word(state, TIMERS + 8) == AEVUM_BUS_READY);
    tick(state, 1);
    assert(read_word(state, TIMERS + 4) == (AEVUM_BUS_READY | 2));
    assert(read_word(state, TIMERS + 8) == (AEVUM_BUS_READY | 1));
    assert(read_word(state, TIMERS + 20) == (AEVUM_BUS_READY | 3));
    assert(write_word(state, TIMERS + 8, 0) == AEVUM_BUS_READY);
    assert(read_word(state, TIMERS + 8) == AEVUM_BUS_READY);
    assert(write_word(state, TIMERS, 0) == AEVUM_BUS_READY);
    tick(state, 5);
    assert(read_word(state, TIMERS + 8) == AEVUM_BUS_READY);
    assert(read_word(state, TIMERS + 24) == (AEVUM_BUS_READY | 1));
}

static uint64_t write_lanes(uint8_t *state, uint32_t address, uint32_t value, uint32_t lanes)
{
    return aevum_devices_bus(state, AEVUM_BUS_WRITE, address, value, lanes);
}

static void test_text_registers(uint8_t *state)
{
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    assert(read_word(state, MODE) == AEVUM_BUS_READY);
    assert(read_word(state, CURSOR) == AEVUM_BUS_READY);
    assert(read_word(state, CURSOR_STYLE) == (AEVUM_BUS_READY | 0xfe03));
    assert(write_word(state, MODE, 2) == AEVUM_BUS_READY);
    assert(read_word(state, MODE) == (AEVUM_BUS_READY | 2));
    assert(write_word(state, MODE, 3) == FAILURE);
    assert(read_word(state, MODE) == (AEVUM_BUS_READY | 2));
    assert(write_lanes(state, MODE, 1, 1) == FAILURE);
    assert(aevum_devices_bus(state, AEVUM_BUS_READ, MODE, 0, 3) == FAILURE);
    assert(write_word(state, MODE + 1, 1) == FAILURE);
    assert(write_word(state, CURSOR, 0xabcd1234) == AEVUM_BUS_READY);
    assert(read_word(state, CURSOR) == (AEVUM_BUS_READY | 0x1234));
    assert(write_word(state, CURSOR_STYLE, 0xffff0102) == AEVUM_BUS_READY);
    assert(read_word(state, CURSOR_STYLE) == (AEVUM_BUS_READY | 0x0102));
    /* Bits 7:2 are unused and read as zero. */
    assert(write_word(state, CURSOR_STYLE, 0x12ff) == AEVUM_BUS_READY);
    assert(read_word(state, CURSOR_STYLE) == (AEVUM_BUS_READY | 0x1203));
    assert(read_word(state, MODE + 12) == FAILURE);
    assert(write_word(state, MODE + 0xffc, 0) == FAILURE);
    assert(aevum_devices_valid(state));
}

static void test_text_ram_and_font_bus(uint8_t *state)
{
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    /* Reset fills every cell with the pair 20 07, which reads as 0x07200720. */
    assert(read_word(state, TEXT) == (AEVUM_BUS_READY | 0x07200720));
    assert(read_word(state, TEXT + 4796) == (AEVUM_BUS_READY | 0x07200720));
    assert(read_word(state, TEXT + 4800) == FAILURE);
    assert(write_word(state, TEXT + 4800, 0) == FAILURE);

    /* Byte lanes: lane 0 is the character, lane 1 the attribute of the even cell. */
    assert(write_lanes(state, TEXT, 0x00001e41, 3) == AEVUM_BUS_READY);
    assert(read_word(state, TEXT) == (AEVUM_BUS_READY | 0x07201e41));
    assert(write_lanes(state, TEXT, 0x00550000, 4) == AEVUM_BUS_READY);
    assert(read_word(state, TEXT) == (AEVUM_BUS_READY | 0x07551e41));
    assert(aevum_devices_bus(state, AEVUM_BUS_READ, TEXT, 0, 8) == (AEVUM_BUS_READY | 0x07000000));
    assert(write_lanes(state, TEXT + 4796, 0x99000000, 8) == AEVUM_BUS_READY);
    assert(read_word(state, TEXT + 4796) == (AEVUM_BUS_READY | 0x99200720));

    /* Glyph 0x20 is all zero. Glyph 0x41 has some set rows. */
    for (uint32_t row = 0; row < 16; row += 4) {
        assert(read_word(state, FONT + 16 * 0x20 + row) == AEVUM_BUS_READY);
    }
    uint32_t seen = 0;
    for (uint32_t row = 0; row < 16; row += 4) {
        seen |= (uint32_t)(read_word(state, FONT + 16 * 0x41 + row) & 0xffffffff);
    }
    assert(seen != 0);

    /* Font RAM is writable by bytes and words, and the last byte is addressable. */
    assert(write_word(state, FONT + 16 * 0x20, 0x01020304) == AEVUM_BUS_READY);
    assert(read_word(state, FONT + 16 * 0x20) == (AEVUM_BUS_READY | 0x01020304));
    assert(write_lanes(state, FONT + 4092, 0xaa000000, 8) == AEVUM_BUS_READY);
    assert((read_word(state, FONT + 4092) & 0xff000000) == 0xaa000000);
    assert(read_word(state, FONT + 4096 + 12) == FAILURE); /* F005A00C is unmapped */

    /* Reset restores the boot font and the blank text plane. */
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    assert(read_word(state, FONT + 16 * 0x20) == AEVUM_BUS_READY);
    assert(read_word(state, TEXT) == (AEVUM_BUS_READY | 0x07200720));
    assert(read_word(state, MODE) == AEVUM_BUS_READY);
}

static void expect_irq_source(uint8_t *state, uint32_t bit, uint32_t level)
{
    assert(read_word(state, IRQ_PENDING) == (AEVUM_BUS_READY | (1u << bit)));
    assert(aevum_devices_irq(state) == 0);
    assert(write_word(state, IRQ_ENABLE, 1u << bit) == AEVUM_BUS_READY);
    assert(aevum_devices_irq(state) == 1);
    assert(write_word(state, IRQ_ACK, 1u << bit) == AEVUM_BUS_READY);
    if (level) {
        /* A level source still asserted sets the bit again in the same edge's tick. */
        assert(read_word(state, IRQ_PENDING) == AEVUM_BUS_READY);
        tick(state, 1);
        assert(read_word(state, IRQ_PENDING) == (AEVUM_BUS_READY | (1u << bit)));
    } else {
        assert(read_word(state, IRQ_PENDING) == AEVUM_BUS_READY);
        assert(aevum_devices_irq(state) == 0);
    }
    assert(write_word(state, IRQ_ENABLE, 0) == AEVUM_BUS_READY);
    write_word(state, IRQ_ACK, 0x3f);
}

static void test_irq_registers(uint8_t *state)
{
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    assert(read_word(state, IRQ_PENDING) == AEVUM_BUS_READY);
    assert(read_word(state, IRQ_ENABLE) == AEVUM_BUS_READY);
    assert(write_word(state, IRQ_PENDING, 1) == FAILURE);
    assert(read_word(state, IRQ_ACK) == FAILURE);
    assert(read_word(state, IRQ_ACK + 4) == FAILURE);
    assert(write_word(state, IRQ_ENABLE, 0xffffffe5) == AEVUM_BUS_READY);
    assert(read_word(state, IRQ_ENABLE) == (AEVUM_BUS_READY | 0xe5));
    write_word(state, IRQ_ENABLE, 0);
}

static void test_irq_sources_latch_and_ack(uint8_t *state)
{
    test_irq_registers(state);
    /* Timer 0 and timer 1: reload 2 expires on the second tick. */
    assert(write_word(state, TIMERS, 2) == AEVUM_BUS_READY);
    tick(state, 1);
    assert(read_word(state, IRQ_PENDING) == AEVUM_BUS_READY);
    tick(state, 1);
    expect_irq_source(state, 0, 0);
    assert(write_word(state, TIMERS, 0) == AEVUM_BUS_READY);
    assert(write_word(state, TIMERS + 16, 1) == AEVUM_BUS_READY);
    tick(state, 1);
    expect_irq_source(state, 1, 0);
    assert(write_word(state, TIMERS + 16, 0) == AEVUM_BUS_READY);
    /* Same-edge ordering: an ACK before the tick of an expiry edge leaves the bit set. */
    assert(write_word(state, TIMERS, 1) == AEVUM_BUS_READY);
    assert(write_word(state, IRQ_ACK, 1) == AEVUM_BUS_READY);
    tick(state, 1);
    assert(read_word(state, IRQ_PENDING) == (AEVUM_BUS_READY | 1));
    write_word(state, TIMERS, 0);
    write_word(state, IRQ_ACK, 0x3f);

    /* Input FIFO: a level source. */
    assert(aevum_input_push(state, 0x07000041));
    assert(read_word(state, IRQ_PENDING) == AEVUM_BUS_READY);
    tick(state, 1);
    expect_irq_source(state, 2, 1);
    assert(read_word(state, INPUT + 4) == (AEVUM_BUS_READY | 0x07000041));
    tick(state, 1);
    write_word(state, IRQ_ACK, 4);
    assert(read_word(state, IRQ_PENDING) == AEVUM_BUS_READY);

    assert(aevum_disk_service(state, 0));
    /* Disk: complete (status 2) on the edge of completion, invalid LBA (status 3) on the command. */
    assert(write_word(state, DISK + 512, 3) == AEVUM_BUS_READY);
    assert(write_word(state, DISK + 520, 1) == AEVUM_BUS_READY);
    tick(state, 1);
    assert(read_word(state, IRQ_PENDING) == AEVUM_BUS_READY);
    tick(state, 1);
    expect_irq_source(state, 3, 0);
    assert(write_word(state, DISK + 512, AEVUM_SECTOR_COUNT) == AEVUM_BUS_READY);
    assert(write_word(state, DISK + 520, 1) == AEVUM_BUS_READY);
    assert(read_word(state, DISK + 516) == (AEVUM_BUS_READY | 3));
    expect_irq_source(state, 3, 0);

    /* Inbound mailbox: a level source until the guest reads the word. */
    assert(aevum_mail_send(state, 9));
    tick(state, 1);
    expect_irq_source(state, 4, 1);
    assert(read_word(state, MAIL + 4) == (AEVUM_BUS_READY | 9));
    write_word(state, IRQ_ACK, 0x10);
    tick(state, 1);
    assert(read_word(state, IRQ_PENDING) == AEVUM_BUS_READY);
}

static void test_char_event_push(uint8_t *state)
{
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    assert(aevum_input_push(state, 0x07000041));
    assert(aevum_input_push(state, 0x0710ffff));
    assert(read_word(state, INPUT + 4) == (AEVUM_BUS_READY | 0x07000041));
    assert(read_word(state, INPUT + 4) == (AEVUM_BUS_READY | 0x0710ffff));
}

static void test_irq_state_validation(uint8_t *state)
{
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    assert(aevum_devices_valid(state));
    uint8_t *words = state + AEVUM_FONT_OFFSET + AEVUM_FONT_BYTES;
    for (uint32_t index = 22; index <= 23; index++) {
        words[4 * index + 1] = 2; /* Bit 9 is reserved. */
        assert(!aevum_devices_valid(state));
        words[4 * index + 1] = 1;
        words[4 * index] = 0xff;
        assert(aevum_devices_valid(state));
        words[4 * index] = 0;
        words[4 * index + 1] = 0;
    }
    for (uint32_t index = 25; index < 32; index++) {
        words[4 * index] = 1;
        assert(!aevum_devices_valid(state));
        words[4 * index] = 0;
    }
    assert(aevum_devices_valid(state));
}

int main(void)
{
    uint8_t *state = calloc(AEVUM_DEVICE_BYTES, 1);
    assert(state != NULL);
    aevum_devices_reset(state, AEVUM_RAM_BYTES);
    test_video(state);
    test_input_and_mail(state);
    test_timers(state);
    test_disk(state);
    test_disk_last_sector(state);
    test_disk_sectors(state);
    test_adapter_commands(state);
    test_adapter_refusals(state);
    test_adapter_resident(state);
    test_adapter_host(state);
    test_adapter_reset_and_validity(state);
    test_text_registers(state);
    test_text_ram_and_font_bus(state);
    test_irq_sources_latch_and_ack(state);
    test_char_event_push(state);
    test_irq_state_validation(state);
    assert(aevum_devices_valid(state));
    free(state);
    puts("Peripheral register, timing and queue tests passed");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
