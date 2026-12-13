// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cons32.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    const uint64_t program[] = {
        (UINT64_C(1) << 41) | (UINT64_C(18) << 26) | (UINT64_C(1) << 24), // A0 = 4
        (UINT64_C(17) << 26) | (UINT64_C(2) << 11),                      // [A0] = 1
        (UINT64_C(2) << 24) | (UINT64_C(1) << 11),                       // M0 = [A0]
        UINT64_C(2) << 11,                                                // [A0] = M0
    };
    uint8_t ram[8] = {0};
    void *cpu = calloc(1, cons32_cpu_size());
    if (!cpu) {
        return 1;
    }
    cons32_cpu_init(cpu);
    for (unsigned i = 0; i < sizeof(program) / sizeof(*program); i++) {
        if (!cons32_cpu_write_control(cpu, i, program[i])) {
            free(cpu);
            return 1;
        }
        printf("%016" PRIx64 "\n", program[i]);
    }
    unsigned phase = CONS32_FETCH;
    for (unsigned edge = 0; edge < 32 && phase != CONS32_HALTED; edge++) {
        uint32_t addr, value, lanes, waited;
        unsigned cmd = cons32_cpu_bus_request(cpu, &addr, &value, &lanes, &waited);
        uint64_t reply = cons32_memory_cycle(ram, NULL, sizeof(ram), cmd, addr, value, lanes, waited);
        cons32_cpu_tick_bus(cpu, reply);
        phase = (unsigned)cons32_cpu_observe(cpu, CONS32_PHASE);
        printf("%x %x %x %x %09" PRIx64 " %x\n", cmd, addr, value, lanes, reply, phase);
    }
    free(cpu);
    return phase == CONS32_HALTED && ram[4] == 1 ? 0 : 1;
}
