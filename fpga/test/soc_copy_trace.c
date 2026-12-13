// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
#include "cpu_list_bus_test.h"

enum { BANK = 0xf005e100u, LIST = 0x104, DESC = 0x204, DATA = 0x1000, PEER = 0x4000, WORDS = 128 };

static void store(Program *p, unsigned index, uint32_t address, uint32_t value)
{
    unsigned a = 1 + 2 * index;
    emit_constant(p, a, address);
    emit_constant(p, a + 1, value);
    emit(p, (Microinstruction){.alu = ALU_PASS_L, .a = a + 1, .dest_kind = DEST_M_SPACE, .dest = 0});
    emit(p, (Microinstruction){.alu = ALU_PASS_L, .a = a, .mem = MEM_STORE});
}

static void make_program(Program *p, uint32_t peer)
{
    program_init(p);
    emit(p, (Microinstruction){.alu = ALU_NOT, .a = 255, .m = M_ZERO, .dest_kind = DEST_M_SPACE, .dest = 15});
    const uint32_t settings[][2] = {
        {LIST, 0x30000000}, {DESC, DATA}, {DESC + 4, peer}, {DESC + 8, WORDS},
        {DATA, 0xa55a0033}, {DATA + 4 * (WORDS - 1), 0x12345678},
        {BANK, LIST}, {BANK + 4, 2}, {BANK + 8, DESC}, {BANK + 12, 1}, {BANK + 0x24, 1}
    };
    for (unsigned i = 0; i < sizeof settings / sizeof settings[0]; i++) {
        store(p, i, settings[i][0], settings[i][1]);
    }
    emit_constant(p, 90, BANK + 0x28);
    emit_constant(p, 91, peer);
    for (unsigned i = 0; i < 240; i++) {
        emit(p, (Microinstruction){.alu = ALU_PASS_L, .a = 90, .mem = MEM_LOAD, .dest_kind = DEST_A, .dest = 201});
        for (unsigned j = 0; j < 4; j++) emit(p, (Microinstruction){0});
    }
    emit(p, (Microinstruction){.alu = ALU_PASS_L, .a = 91, .mem = MEM_LOAD, .dest_kind = DEST_A, .dest = 200});
}

static void command_program(Program *p, uint32_t release_edge)
{
    program_init(p);
    emit(p, (Microinstruction){.alu = ALU_NOT, .a = 255, .m = M_ZERO, .dest_kind = DEST_M_SPACE, .dest = 15});
    const uint32_t pairs[][2] = {
        {0x1005b400, 0x1234}, {0x60000003, 0}, {0x70000000, 4}, {0x50000001, 0},
        {0x5000000f, 0}, {0x60000001, 4},
        {0x20000000, 520}, {0x50000003, 0}, {0x20000005, release_edge}, {0x1005b400, 0x4321},
        {0x20000000, 880}, {0x1005b400, 0x2345}, {0x20000000, 1010}, {0x70000000, 15},
        {0x50000004, 0}, {0, 0}
    };
    unsigned count = release_edge ? 16 : 7;
    for (unsigned i = 0; i < count - 1; i++) {
        store(p, 2 * i, LIST + 8 * i, pairs[i][0]);
        store(p, 2 * i + 1, LIST + 8 * i + 4, pairs[i][1]);
    }
    store(p, 32, BANK, LIST);
    store(p, 33, BANK + 4, count);
    store(p, 34, BANK + 0x24, 1);
    emit_constant(p, 90, BANK + 0x30);
    emit_constant(p, 91, DATA);
    for (unsigned i = 0; i < 180; i++) {
        emit(p, (Microinstruction){.alu = ALU_PASS_L, .a = 91, .mem = MEM_LOAD, .dest_kind = DEST_A, .dest = 202});
        emit(p, (Microinstruction){.alu = ALU_PASS_L, .a = 90, .mem = MEM_LOAD, .dest_kind = DEST_A, .dest = 201});
        for (unsigned j = 0; j < 3; j++) emit(p, (Microinstruction){0});
    }
    emit_constant(p, 92, VOICE);
    emit(p, (Microinstruction){.alu = ALU_PASS_L, .a = 92, .mem = MEM_LOAD, .dest_kind = DEST_A, .dest = 203});
    store(p, 35, BANK + 0x34, 0x8000);
    emit(p, (Microinstruction){.alu = ALU_PASS_L, .a = 90, .mem = MEM_LOAD, .dest_kind = DEST_A, .dest = 200});
}

static void write_image(const Program *p, const char *path)
{
    FILE *f = fopen(path, "wb");
    assert(f && fwrite("C32U\3\0\0\0", 1, 8, f) == 8);
    for (unsigned i = 0; i < CONS32_CONTROL_WORDS; i++) {
        for (unsigned j = 0; j < 8; j++) assert(fputc((int)(p->control[i] >> (8 * j) & 255), f) != EOF);
    }
    for (unsigned i = 0; i < CONS32_DISPATCH_WORDS; i++) {
        assert(fputc(p->dispatch[i] & 255, f) != EOF && fputc(p->dispatch[i] >> 8, f) != EOF);
    }
    assert(fclose(f) == 0);
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    bool ram_peer = strcmp(argv[2], "ram") == 0;
    bool conflict = strcmp(argv[2], "conflict") == 0;
    bool waits = conflict || strcmp(argv[2], "wait") == 0;
    bool commands = waits || strcmp(argv[2], "local") == 0;
    assert(commands || ram_peer || strcmp(argv[2], "scratch") == 0);
    Program p;
    if (commands) command_program(&p, conflict ? 718 : waits ? 720 : 0);
    else make_program(&p, ram_peer ? PEER : CONS32_BLIT_SCRATCH_BASE);
    write_image(&p, argv[1]);
    Bench b;
    bench_init(&b, &p);
    Cpu *cpu = b.cpu;
    cpu->list_bus.enabled = true;
    ListChannel *ch = &cpu->list.channels[0];
    ch->config = (ListConfig){.authority = LIST_GRAPHICS, .data_base = DATA, .data_bytes = 4 * WORDS,
                              .graphics_base = CONS32_BLIT_SCRATCH_BASE, .graphics_bytes = 4 * WORDS};
    if (commands) ch->config = (ListConfig){.authority = LIST_SOUND | 0x100};
    unsigned writes = 0;
    while (cpu->exec.phase != CONS32_HALTED) {
        assert(cpu->exec.phase != CONS32_FAULTED && cpu->exec.clocks < 4096);
        uint32_t bus[8];
        list_bench_step(&b, bus);
        // Public v12 admits a scratch peer. Rebind the admitted window for the ordinary-RAM FPGA profile.
        if (ram_peer && ch->state == LIST_ACCEPTED) ch->config.graphics_base = PEER;
        if (conflict && cpu->exec.clocks == 718) {
            assert(bus[5] == 1 && bus[0] == CONS32_BUS_READ && bus[7] == 0);
        }
        if (commands && bus[5] == 2 && bus[0] == CONS32_BUS_WRITE && bus[7] == 1) {
            assert(bus[1] == VOICE);
            if (bus[2] == 0x4321) assert(cpu->exec.clocks == (conflict ? 720u : 721u));
            fprintf(stderr, "C MOVE %x on edge %llu\n", bus[2], (unsigned long long)cpu->exec.clocks);
            writes++;
        }
        for (unsigned i = 0; i < 8; i++) printf("%x ", bus[i]);
        printf("%x %x %x %x", cpu->exec.pc, cpu->exec.phase, ch->state, ch->progress);
        if (commands) printf(" %x %x", ch->pc, ch->events);
        putchar('\n');
    }
    assert(ch->state == LIST_DONE);
    if (commands) {
        unsigned expected = waits ? 0x18008 : 0x18000;
        assert(writes == (waits ? 5u : 3u));
        assert(bench_a(&b, 203) == (waits ? 0x2345u : 0x1234u));
        assert(bench_a(&b, 201) == expected && bench_a(&b, 200) == (expected & ~0x8000u));
    } else {
        assert(ch->progress == WORDS && bench_a(&b, 201) == LIST_DONE);
        assert(bench_a(&b, 200) == 0xa55a0033);
        if (ram_peer) assert(le_read(b.ram + PEER + 4 * (WORDS - 1)) == 0x12345678);
    }
    bench_free(&b);
    return ferror(stdout);
}
