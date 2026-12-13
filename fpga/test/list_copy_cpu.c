// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cpu_image.h"
#include "cpu_state.h"
#include "cons32_machine.h"
#include <assert.h>
#include <stdlib.h>

static uint8_t devices[CONS32_DEVICE_BYTES], ram[CONS32_RAM_BYTES], rom[CONS32_ROM_BYTES];

int main(int argc, char **argv)
{
    assert(argc == 3);
    Cpu *cpu = calloc(1, cons32_cpu_size());
    assert(cpu);
    cons32_cpu_init(cpu);
    assert(load_image(cpu, argv[1]));
    FILE *file = fopen(argv[2], "rb");
    char header[8];
    assert(file && fread(header, 1, 8, file) == 8 && !memcmp(header, "C32N\6\0\0\0", 8));
    size_t length = fread(ram, 1, sizeof(ram), file);
    assert(length && length < sizeof(ram) && feof(file) && fclose(file) == 0);
    cons32_devices_reset(devices, sizeof(ram));
    cpu->list_bus.enabled = true;
    for (unsigned edge = 0; edge < 16000000; edge++) {
        uint32_t port[8];
        cons32_machine_step(cpu, ram, rom, sizeof(ram), devices, port);
        assert(cpu->list_bus.request.command == 0);
        if (cpu->exec.phase == CONS32_HALTED || cpu->exec.phase == CONS32_FAULTED) {
            break;
        }
    }
    uint32_t result = cons32_cpu_observe(cpu, CONS32_TOS);
    if (cpu->exec.phase != CONS32_HALTED || result != 0x600d) {
        fprintf(stderr, "byte-copy guest phase %u, result %08x\n", cpu->exec.phase, result);
        return 1;
    }
    puts("160 guest CPU byte copies passed with destination guard bytes intact");
    free(cpu);
    return 0;
}
