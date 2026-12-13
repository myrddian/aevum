// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cpu_list_bus_test.h"
#include "list_bus.h"
#include "video_blit.h"
#include <stdio.h>

enum { TEST_EDGES = 200, RASTER = 0xf0000000u };

static void lock_raster(Bench *bench)
{
    video_extension_write(bench->devices, VIDEO_BUFFER_ACTIVE, 1);
    video_extension_write(bench->devices, VIDEO_BLIT_DST, RASTER);
    video_extension_write(bench->devices, VIDEO_BLIT_DST_STRIDE, 0);
    video_extension_write(bench->devices, VIDEO_BLIT_SIZE, 0x00010004);
    assert(video_blit_start(bench->devices, VIDEO_BLIT_FILL) == CONS32_BUS_READY);
}

static void start_lists(Bench *bench)
{
    Cpu *cpu = bench->cpu;
    const ListDeviceView view = {.ram_bytes = CONS32_RAM_BYTES};
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t base = LIST_WORD + i * 64;
        cpu->list.channels[i].config = (ListConfig){.list_base = base, .list_count = 1};
        le_write(bench->ram + base, UINT32_C(0x70000000));
        le_write(bench->ram + base + 4, 0);
        assert(list_control_access(&cpu->list, bench->devices, &view, CONS32_BUS_WRITE,
                                   LIST_CONTROL_BASE + 0x124 + i * 0x80, 1, 15,
                                   CONS32_BUS_PROFILE_V5_1) == CONS32_BUS_READY);
    }
}

static void program_image(Program *program, const char *path)
{
    program_init(program);
    emit(program, (Microinstruction){.alu = ALU_PASS_L, .mem = MEM_STORE});
    for (uint32_t i = 0; i < TEST_EDGES; i++) {
        emit(program, (Microinstruction){0});
    }
    FILE *file = fopen(path, "w");
    assert(file);
    for (uint32_t i = 0; i < CONS32_CONTROL_WORDS; i++) {
        fprintf(file, "%016llx\n", (unsigned long long)program->control[i]);
    }
    assert(fclose(file) == 0);
}

// Only normal pair fetches, and a single admitted sound MOVE which completes on its first presentation.
static void requests(const Cpu *cpu)
{
    uint32_t normal = 0, timed = 0;
    ListRequest requests[4] = {0};
    for (uint32_t i = 0; i < 4; i++) {
        if (!list_request(&cpu->list, i, &requests[i])) {
            continue;
        }
        if (requests[i].priority == LIST_NORMAL) {
            normal |= 1u << i;
        } else if (cpu->list_bus.request.command == 0) {
            assert(requests[i].priority == LIST_TIMED);
            timed |= 1u << i;
        }
    }
    printf("%x %x", normal, timed);
    for (uint32_t i = 0; i < 4; i++) {
        printf(" %x %x %x", requests[i].command, requests[i].address, requests[i].data);
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    Program program;
    program_image(&program, argv[1]);
    Bench bench;
    bench_init(&bench, &program);
    Cpu *cpu = bench.cpu;
    cpu->list_bus.enabled = true;
    cpu->exec.a[0] = RASTER;
    cpu->exec.m[0] = 0xe13579bd;
    uint32_t seen = 0, timed_writes = 0, parked = 0, retried = 0;
    for (uint32_t edge = 0; cpu->exec.phase != CONS32_HALTED; edge++) {
        assert(edge < TEST_EDGES + 20);
        if (edge == 2) {
            lock_raster(&bench);
            list_bench_timed(cpu, 0, cpu->exec.clocks + 1);
            video_extension_write(bench.devices, VIDEO_BLIT_REMAINING, 1);
        }
        if (edge == 16) {
            start_lists(&bench);
        }
        requests(cpu);
        uint32_t port[8];
        uint32_t event = list_bench_step(&bench, port);
        for (unsigned i = 0; i < 8; i++) {
            printf(" %x", port[i]);
        }
        printf(" %x %x %x\n", cpu->exec.pc, cpu->exec.phase, event);
        if (port[5] >= 2) {
            seen |= 1u << (port[5] - 2);
        }
        timed_writes += port[0] == CONS32_BUS_WRITE && port[1] == VOICE && port[7] == 1;
        parked += port[5] == 1 && port[7] == 2;
        retried += port[5] == 1 && port[1] == RASTER && port[4] > 0 && port[7] == 1;
    }
    assert(seen == 15 && timed_writes == 1 && parked == 1 && retried == 1);
    fprintf(stderr, "C machine: four channels, one certified lock loan, one sound MOVE, one CPU retry, HALT %llu\n",
            (unsigned long long)cpu->exec.clocks);
    bench_free(&bench);
    return 0;
}
