// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cpu_image.h"
#include "cpu_state.h"
#include "cons32_machine.h"
#include <assert.h>
#include <stdlib.h>

static uint8_t devices[CONS32_DEVICE_BYTES], ram[CONS32_RAM_BYTES], rom[CONS32_ROM_BYTES];

static void load_guest(const char *path)
{
    char header[8];
    FILE *f = fopen(path, "rb");
    assert(f && fread(header, 1, 8, f) == 8 && memcmp(header, "C32N\6\0\0\0", 8) == 0);
    size_t bytes = fread(ram, 1, sizeof(ram), f);
    assert(bytes > 0 && bytes < sizeof(ram) && feof(f) && fclose(f) == 0);
    le_write(rom, 0x13579bdf);
}

static void reply_to_disk(void)
{
    uint32_t lba, tag;
    uint8_t sector[CONS32_SECTOR_BYTES];
    uint32_t command = cons32_disk_request(devices, &lba, &tag, NULL);
    assert(command == 1 && lba == 7);
    for (unsigned i = 0; i < sizeof(sector) / 2; i++) {
        sector[2*i] = (uint8_t)i;
        sector[2*i+1] = 0x41;
    }
    assert(cons32_disk_reply(devices, command, lba, tag, 1, sector));
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    Cpu *cpu = calloc(1, cons32_cpu_size());
    assert(cpu);
    cons32_cpu_init(cpu);
    assert(load_image(cpu, argv[1]));
    cpu->list_bus.enabled = true;
    load_guest(argv[2]);
    cons32_devices_reset(devices, sizeof(ram));
    assert(cons32_disk_service(devices, CONS32_DISK_EXTERNAL));
    uint32_t stereo = 0, previous = 0;
    for (unsigned edge = 1; edge <= 500000; edge++) {
        uint32_t port[8];
        if (edge == 16) assert(cons32_input_push(devices, 0x01010004));
        if (edge == 1258) reply_to_disk();
        cons32_machine_step(cpu, ram, rom, sizeof(ram), devices, port);
        int16_t pcm[2];
        if (cons32_audio_read(devices, pcm, 1)) {
            stereo = previous;
            previous = (uint16_t)pcm[0] | (uint32_t)(uint16_t)pcm[1] << 16;
        }
        printf("%x %x %x %x %x %x %x %x %x %x", port[0], port[1], port[2], port[3], port[4],
               port[5], port[6], port[7], cpu->exec.phase, stereo);
        for (unsigned i=0; i<4; i++) {
            const ListChannel *ch = &cpu->list.channels[i];
            printf(" %x %x %x", ch->state | ch->error << 8, ch->pc, ch->events);
        }
        putchar('\n');
        if (cpu->exec.phase == CONS32_HALTED || cpu->exec.phase == CONS32_FAULTED) break;
    }
    assert(cpu->exec.phase == CONS32_HALTED && le_read(ram + 0x6000) == 0x600dcafe);
    fprintf(stderr, "C native I/O guest halted on edge %llu\n", (unsigned long long)cpu->exec.clocks);
    free(cpu);
    return ferror(stdout);
}
