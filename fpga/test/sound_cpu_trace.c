// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cpu_image.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t devices[AEVUM_DEVICE_BYTES];


int main(int argc, char **argv)
{
    void *cpu = calloc(1, aevum_cpu_size());
    if (argc != 2 || !cpu) {
        free(cpu);
        return 1;
    }
    aevum_cpu_init(cpu);
    if (!load_image(cpu, argv[1])) {
        free(cpu);
        return 1;
    }
    aevum_devices_reset(devices, 1u << 24);
    uint32_t previous = 0, output = 0;
    for (unsigned i = 0; i < 12000; i++) {
        uint32_t addr, data, lanes, waited;
        unsigned cmd = aevum_cpu_bus_request(cpu, &addr, &data, &lanes, &waited);
        uint64_t reply = cmd ? aevum_devices_bus_v8(devices, cmd, addr, data, lanes, false) : 0;
        aevum_cpu_tick_bus(cpu, reply);
        sound_tick_ingress(devices, 0);
        int16_t pcm[2];
        if (aevum_audio_read(devices, pcm, 1)) {
            output = previous;
            previous = (uint16_t)pcm[0] | (uint32_t)(uint16_t)pcm[1] << 16;
        }
        printf("%x %x %x %x %09" PRIx64 " %x %x %x\n", cmd, addr, data, lanes, reply,
               (unsigned)aevum_cpu_observe(cpu, AEVUM_PHASE), aevum_cpu_read_scratch(cpu, AEVUM_A, 2), output);
    }
    int ok = aevum_cpu_read_scratch(cpu, AEVUM_A, 2) == UINT32_MAX && previous != 0;
    free(cpu);
    return !ok || ferror(stdout);
}
