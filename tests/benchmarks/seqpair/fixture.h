/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef SEQ_PAIR_FIXTURE_H
#define SEQ_PAIR_FIXTURE_H

#include "cpu_list_bus_test.h"

static inline void pair_machine(Bench *bench, const Program *program, uint32_t contract)
{
    bench_init(bench, program);
    if (contract == 9) {
        free(bench->devices);
        uint32_t bytes = aevum_devices_bytes(AEVUM_GRAPHICS_V2, 65536, 16384, 32768, 16777216);
        bench->devices = calloc(bytes, 1);
        assert(bench->devices != NULL);
        assert(aevum_devices_configure(bench->devices, bytes, AEVUM_GRAPHICS_V2, 65536, 16384,
                                        32768, 16777216) == bytes);
        aevum_devices_reset(bench->devices, AEVUM_RAM_BYTES);
    }
    assert(aevum_cpu_configure(bench->cpu, contract));
    aevum_machine_seq_reset(bench->cpu, bench->devices);
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
