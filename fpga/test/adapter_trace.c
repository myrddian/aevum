// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
/* Drives the C model's I/O adapter (peripherals v15) through every command, every sense row and
 * every refusal, and prints the trace that fpga/test/adapter_test.sv replays against the RTL. Each
 * access is one edge, as on the RTL bench. Every slot is a host medium, as every slot is an hps_io
 * disk on MiSTer, and the v9 alias is host-served too.
 *
 *   A cmd address data lanes value refusal   one access; refusal 7 is a bus error
 *   P address value                          read each edge until not busy, then expect value
 *   E edges                                  idle edges
 *   M target sectors read-only               mount, then one idle edge
 *   H target lba command success argument    serve a block step; the seed of a READ, the sum of a WRITE
 *   Q pending                                IRQ source 3 since the last Q, then acknowledge it
 *   R                                        reset */

#include "adapter_trace.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#define IRQ_PENDING UINT32_C(0xf005a000)
#define IRQ_ACK UINT32_C(0xf005a008)

enum { BUSY = 1 };

static uint8_t state[CONS32_DEVICE_BYTES];

static uint64_t bus(uint32_t command, uint32_t address, uint32_t data, uint32_t lanes)
{
    return cons32_devices_bus_profile(state, command, address, data, lanes, CONS32_BUS_PROFILE_V5_1);
}

uint32_t transact(uint32_t command, uint32_t address, uint32_t data, uint32_t lanes)
{
    uint64_t reply = bus(command, address, data, lanes);
    cons32_devices_tick(state);
    uint32_t refusal = 0;
    if (reply & CONS32_BUS_ERROR) {
        refusal = 7;
    } else if (reply & CONS32_BUS_REFUSED) {
        refusal = (uint32_t)(reply >> CONS32_BUS_REFUSAL_SHIFT) & 0xffu;
    }
    uint32_t value = command == CONS32_BUS_READ && refusal == 0 ? (uint32_t)reply : 0;
    printf("A %u %08x %08x %x %08x %u\n", command, address, data, lanes, value, refusal);
    return value;
}

uint32_t get(uint32_t address)
{
    return transact(CONS32_BUS_READ, address, 0, 15);
}

void put(uint32_t address, uint32_t value)
{
    transact(CONS32_BUS_WRITE, address, value, 15);
}

void poll(uint32_t address)
{
    uint32_t value;
    do {
        value = (uint32_t)bus(CONS32_BUS_READ, address, 0, 15);
        cons32_devices_tick(state);
    } while (value == BUSY);
    printf("P %08x %08x\n", address, value);
}

void mount(uint32_t target, uint32_t sectors, uint32_t read_only)
{
    assert(cons32_adapter_mount(state, target, sectors, read_only));
    cons32_devices_tick(state);
    printf("M %u %08x %u\n", target, sectors, read_only);
}

void interrupt(void)
{
    uint32_t pending = (uint32_t)bus(CONS32_BUS_READ, IRQ_PENDING, 0, 15) >> 3 & 1u;
    bus(CONS32_BUS_WRITE, IRQ_ACK, 8, 15);
    printf("Q %u\n", pending);
}

void reset_machine(void)
{
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    printf("R\n");
}

static void fill_block(uint8_t *block, uint32_t seed)
{
    for (uint32_t index = 0; index < CONS32_SECTOR_BYTES / 2; index++) {
        block[2 * index] = (uint8_t)(seed + index);
        block[2 * index + 1] = (uint8_t)((seed + index) >> 8);
    }
}

static uint32_t block_sum(const uint8_t *block)
{
    uint32_t sum = 0;
    for (uint32_t index = 0; index < CONS32_SECTOR_BYTES / 2; index++) {
        sum += (uint32_t)(block[2 * index] | block[2 * index + 1] << 8) * (index + 1);
    }
    return sum;
}

void serve(bool v9, uint32_t success, uint32_t seed)
{
    uint32_t target = 0, lba, tag, command, edges = 0;
    uint8_t block[CONS32_SECTOR_BYTES];
    while ((command = v9 ? cons32_disk_request(state, &lba, &tag, block)
                         : cons32_adapter_request(state, &target, &lba, &tag, block)) == 0) {
        cons32_devices_tick(state);
        assert(++edges < 4);
    }
    if (edges != 0) {
        printf("E %u\n", edges);
    }
    uint32_t argument = command == CONS32_ADAPTER_WRITE ? block_sum(block) : seed;
    fill_block(block, seed);
    printf("H %u %08x %u %u %08x\n", target, lba, command, success, argument);
    if (v9) {
        assert(cons32_disk_reply(state, command, lba, tag, success, block));
    } else {
        assert(cons32_adapter_reply(state, target, lba, tag, success, block));
    }
}

void load(uint32_t target, const uint8_t *cdb)
{
    put(TARGET, target);
    for (uint32_t index = 0; index < 3; index++) {
        const uint8_t *bytes = cdb + 4 * index;
        put(CDB0 + 4 * index, bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
                                  (uint32_t)bytes[3] << 24);
    }
    put(ISSUE, 1);
}

void exact(uint32_t target, const uint8_t *cdb)
{
    load(target, cdb);
    assert(get(STATE) == BUSY);
    assert(get(STATE) != BUSY);
    get(STATUS);
    get(RESIDUE);
    interrupt();
}

void polled(uint32_t target, const uint8_t *cdb)
{
    load(target, cdb);
    poll(STATE);
    get(STATUS);
    get(RESIDUE);
    interrupt();
}

void dump(uint32_t words)
{
    for (uint32_t index = 0; index < words; index++) {
        get(DISK + 4 * index);
    }
}

void pattern(uint32_t words, uint32_t seed)
{
    for (uint32_t index = 0; index < words; index++) {
        put(DISK + 4 * index, seed * 0x01010101u + index * 0x00020406u);
    }
}

void request_sense(uint32_t target, uint8_t allocation)
{
    const uint8_t cdb[12] = {0x03, 0, 0, 0, allocation};
    polled(target, cdb);
    dump(6);
}

int main(void)
{
    cons32_devices_reset(state, CONS32_RAM_BYTES);
    assert(cons32_disk_service(state, CONS32_DISK_EXTERNAL));
    mount(0, 100, 0);
    mount(1, 100, 1);
    mount(9, UINT32_MAX, 0);
    registers();
    commands();
    checks();
    transfers();
    failures();
    alias();
    media();
    printf("X\n");
    return ferror(stdout);
}
