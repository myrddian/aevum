// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
/* The cases of the adapter trace. Slot 0 holds a writable medium of 100 blocks, slot 1 a read-only
 * one of 100 blocks and slot 9 one of 2^32 - 1 blocks. Slots 2-8 start empty. */

#include "adapter_trace.h"

static const uint8_t test_unit_ready[12] = {0x00};
static const uint8_t read_capacity[12] = {0x25};
static const uint8_t read_one[12] = {0x28, 0, 0, 0, 0, 0, 0, 0, 1};
static const uint8_t write_one[12] = {0x2a, 0, 0, 0, 0, 0, 0, 0, 1};
static const uint8_t read_three[12] = {0x28, 0, 0, 0, 0, 5, 0, 0, 3};

static void inquiry(uint32_t target, uint8_t allocation)
{
    const uint8_t cdb[12] = {0x12, 0, 0, 0, allocation};
    polled(target, cdb);
    dump(11);
}

/* Holes, widths, directions, values and the readback of an idle adapter. */
void registers(void)
{
    transact(CONS32_BUS_READ, DISK + 0x230, 0, 15);
    transact(CONS32_BUS_WRITE, DISK + 0x230, 1, 15);
    transact(CONS32_BUS_READ, DISK + 0xffc, 0, 15);
    for (uint32_t address = TARGET; address <= RESIDUE; address += 4) {
        get(address);
    }
    transact(CONS32_BUS_READ, TARGET, 0, 3);
    transact(CONS32_BUS_WRITE, CDB0, 0x12, 1);
    transact(CONS32_BUS_WRITE, ISSUE, 1, 14);
    transact(CONS32_BUS_READ, STATE, 0, 12);
    put(STATE, 0);
    put(STATUS, 0);
    put(RESIDUE, 0);
    put(TARGET, 16);
    put(ISSUE, 0);
    put(ISSUE, 4);
    put(ISSUE, 2);
    put(ISSUE, UINT32_MAX);
    put(TARGET, 15);
    put(CDB0, 0x11223344);
    put(CDB0 + 4, 0x55667788);
    put(CDB0 + 8, 0x99aabbcc);
    for (uint32_t address = TARGET; address < ISSUE; address += 4) {
        get(address);
    }
    put(ISSUE, 3);
    get(STATE);
    get(V9_SECTORS);
    get(V9_COMMAND);
}

/* Unit attention, the sense latch, selection timeout and an unknown opcode. */
void commands(void)
{
    static const uint8_t unknown[12] = {0x55};
    pattern(12, 0x5a);
    exact(0, test_unit_ready);
    request_sense(0, 18);
    request_sense(0, 18);
    exact(0, test_unit_ready);
    exact(12, test_unit_ready);
    exact(15, test_unit_ready);
    exact(0, unknown);
    pattern(12, 0x33);
    inquiry(1, 36);
    request_sense(1, 18);
    exact(1, test_unit_ready);
    request_sense(0, 18);
    request_sense(4, 18);
}

/* Every check of the command tick, and the allocation lengths of returned data. */
void checks(void)
{
    static const uint8_t thirty_three[12] = {0x28, 0, 0, 0, 0, 0, 0, 0, 33};
    static const uint8_t none[12] = {0x28, 0, 0, 0, 0, 200, 0, 0, 0};
    static const uint8_t past[12] = {0x28, 0, 0, 0, 0, 99, 0, 0, 2};
    static const uint8_t at_capacity[12] = {0x28, 0, 0, 0, 0, 100, 0, 0, 1};
    static const uint8_t past_largest[12] = {0x28, 0, 0xff, 0xff, 0xff, 0xff, 0, 0, 1};
    static const uint8_t no_inquiry[12] = {0x12};
    static const uint8_t no_sense[12] = {0x03};
    exact(3, test_unit_ready);
    exact(3, read_one);
    inquiry(3, 36);
    pattern(4, 0x21);
    polled(1, read_capacity);
    dump(3);
    exact(9, test_unit_ready);
    polled(9, read_capacity);
    dump(3);
    exact(1, thirty_three);
    exact(1, none);
    exact(1, past);
    exact(1, at_capacity);
    exact(9, past_largest);
    exact(1, write_one);
    request_sense(1, 4);
    pattern(11, 0x44);
    inquiry(0, 8);
    inquiry(0, 3);
    inquiry(0, 40);
    exact(0, no_inquiry);
    exact(0, no_sense);
}

/* A three-block READ through its data states, with the refusals of each state. */
static void read_blocks(void)
{
    load(0, read_three);
    get(STATE);
    serve(false, 1, 0x1100);
    poll(STATE);
    get(RESIDUE);
    interrupt();
    dump(2);
    get(DISK + 508);
    put(TARGET, 2);
    put(CDB0, 0);
    put(ISSUE, 1);
    put(V9_LBA, 3);
    put(V9_COMMAND, 0);
    transact(CONS32_BUS_WRITE, DISK + 8, 0xdeadbeef, 6);
    get(DISK + 8);
    put(ISSUE, 2);
    get(STATE);
    get(DISK);
    put(DISK, 1);
    put(ISSUE, 2);
    put(ISSUE, 3);
    put(ISSUE, 1);
    put(CDB0 + 8, 1);
    get(RESIDUE);
    serve(false, 1, 0x2200);
    poll(STATE);
    get(RESIDUE);
    interrupt();
    dump(3);
    put(ISSUE, 2);
    serve(false, 1, 0x3300);
    poll(STATE);
    get(STATUS);
    get(RESIDUE);
    interrupt();
    dump(2);
    get(DISK + 508);
    put(ISSUE, 2);
    put(ISSUE, 3);
    get(STATE);
}

/* The READ, then a two-block WRITE, a release between blocks and the far LBA of the largest slot. */
void transfers(void)
{
    static const uint8_t write_two[12] = {0x2a, 0, 0, 0, 0, 10, 0, 0, 2};
    static const uint8_t read_far[12] = {0x28, 0, 0xff, 0xff, 0xff, 0xfe, 0, 0, 1};
    read_blocks();
    pattern(128, 0x61);
    load(0, write_two);
    get(STATE);
    serve(false, 1, 0);
    poll(STATE);
    get(RESIDUE);
    interrupt();
    pattern(128, 0x72);
    put(ISSUE, 2);
    serve(false, 1, 0);
    poll(STATE);
    get(STATUS);
    get(RESIDUE);
    interrupt();
    load(0, read_three);
    get(STATE);
    serve(false, 1, 0x4400);
    poll(STATE);
    put(ISSUE, 3);
    get(STATE);
    get(STATUS);
    get(RESIDUE);
    interrupt();
    load(9, read_far);
    get(STATE);
    serve(false, 1, 0x5500);
    poll(STATE);
    get(STATUS);
    get(RESIDUE);
    interrupt();
    dump(1);
}

/* Backend failures on the first and on a later block. */
void failures(void)
{
    static const uint8_t read_two[12] = {0x28, 0, 0, 0, 0, 20, 0, 0, 2};
    load(0, read_two);
    get(STATE);
    serve(false, 0, 0x6600);
    poll(STATE);
    get(STATUS);
    get(RESIDUE);
    interrupt();
    dump(1);
    request_sense(0, 18);
    load(0, read_two);
    get(STATE);
    serve(false, 1, 0x7700);
    poll(STATE);
    put(ISSUE, 2);
    serve(false, 0, 0x7800);
    poll(STATE);
    get(STATUS);
    get(RESIDUE);
    interrupt();
    dump(1);
    request_sense(0, 18);
    put(ISSUE, 3);
    get(STATE);
}

/* The v9 registers address target 0, and each controller refuses the other while it is busy. */
void alias(void)
{
    put(V9_LBA, 7);
    put(V9_COMMAND, 1);
    get(V9_STATUS);
    put(ISSUE, 1);
    put(TARGET, 2);
    get(DISK);
    put(V9_LBA, 8);
    serve(true, 1, 0x8800);
    poll(V9_STATUS);
    interrupt();
    dump(2);
    put(V9_COMMAND, 0);
    get(V9_STATUS);
    load(0, read_three);
    get(STATE);
    serve(false, 1, 0x9900);
    poll(STATE);
    interrupt();
    put(V9_LBA, 1);
    put(V9_COMMAND, 1);
    put(V9_COMMAND, 3);
    get(V9_LBA);
    get(V9_STATUS);
    put(ISSUE, 3);
    put(V9_LBA, 65536);
    put(V9_COMMAND, 1);
    get(V9_STATUS);
    interrupt();
    put(V9_COMMAND, 0);
    pattern(128, 0x13);
    put(V9_LBA, 9);
    put(V9_COMMAND, 2);
    serve(true, 1, 0);
    poll(V9_STATUS);
    interrupt();
    put(V9_COMMAND, 0);
}

/* A remount raises a unit attention, an eject empties the slot, and reset keeps both. */
void media(void)
{
    mount(0, 50, 0);
    exact(0, test_unit_ready);
    polled(0, read_capacity);
    dump(2);
    mount(1, 0, 0);
    exact(1, test_unit_ready);
    mount(2, 8, 1);
    interrupt();
    reset_machine();
    for (uint32_t address = TARGET; address <= RESIDUE; address += 4) {
        if (address != ISSUE) {
            get(address);
        }
    }
    exact(2, test_unit_ready);
    exact(2, write_one);
    exact(2, test_unit_ready);
    request_sense(2, 18);
}
