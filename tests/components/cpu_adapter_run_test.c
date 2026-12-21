/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "cpu_list_bus_test.h"

/* A machine run ends at the edge that posts an adapter request, so the host answers between
 * edges at the same edge whatever its budget (peripherals v15, Timing; ABI v23). A run that
 * starts with the request pending runs on while the adapter waits. */

#define ADAPTER UINT32_C(0xf0054210)

static void device_write(Bench *bench, uint32_t address, uint32_t value)
{
    assert(cons32_devices_bus(bench->devices, CONS32_BUS_WRITE, address, value, 15) ==
           CONS32_BUS_READY);
}

static uint32_t adapter_state(Bench *bench)
{
    return (uint32_t)cons32_devices_bus(bench->devices, CONS32_BUS_READ, ADAPTER + 0x14, 0, 15);
}

static uint32_t run(Bench *bench, uint32_t budget)
{
    uint32_t clocks = 0, retired = 0;
    cons32_machine_run(bench->cpu, bench->ram, bench->rom, CONS32_RAM_BYTES, bench->devices,
                       budget, 0, &clocks, &retired);
    return clocks;
}

void test_cpu_adapter_run(void)
{
    Program program;
    Bench bench;
    uint8_t block[CONS32_SECTOR_BYTES] = {0x5a};
    uint32_t target = 0, lba = 0, tag = 0;
    list_loop(&program);
    list_bench_init(&bench, &program);
    assert(cons32_adapter_mount(bench.devices, 1, 8, 0));
    device_write(&bench, ADAPTER, 1);
    device_write(&bench, ADAPTER + 4, 0x28); /* READ(10), LBA 2, one block */
    device_write(&bench, ADAPTER + 8, 0x0200);
    device_write(&bench, ADAPTER + 12, 0x01);
    device_write(&bench, ADAPTER + 16, 1);
    assert(run(&bench, 1000) == 1000 && adapter_state(&bench) == 2); /* the mount's attention */
    device_write(&bench, ADAPTER + 16, 1);
    assert(run(&bench, 1000) == 2 && adapter_state(&bench) == 1);
    assert(cons32_adapter_request(bench.devices, &target, &lba, &tag, NULL) == CONS32_ADAPTER_READ);
    assert(target == 1 && lba == 2);
    assert(run(&bench, 10) == 10 && adapter_state(&bench) == 1); /* a held request waits */
    assert(cons32_adapter_reply(bench.devices, target, lba, tag, 1, block));
    assert(run(&bench, 1000) == 1000 && adapter_state(&bench) == 2);
    assert(cons32_devices_bus(bench.devices, CONS32_BUS_READ, 0xf0054000, 0, 15) ==
           (CONS32_BUS_READY | 0x5a));
    bench_free(&bench);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
