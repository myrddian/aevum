/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "pair.h"

#include "fixture.h"
#include "list_internal.h"
#include "refresh.h"
#include "sound_internal.h"

/* Live CPU, sound mixer and two v12 lists. A signal is due exactly as the
 * other context needs the bus. Replay the CPU issues on the smaller engine. */
enum { CHANGES = 256, GAP = 4, LOW = 64, HIGH = 192 };

typedef struct {
    Bench bench;
    Pair model;
    uint32_t index[2], writes, signals, transitions, max_delay, misses, loads;
    bool loud;
} Run;

static uint32_t target(uint32_t i)
{
    uint64_t n = (uint64_t)(i + 1) * GAP * SOUND_CLOCK_RATE;
    return (uint32_t)((n + CONS32_SAMPLE_RATE - 1) / CONS32_SAMPLE_RATE);
}

static void init_machine(Run *r, uint32_t address)
{
    Program program;
    program_init(&program);
    emit(&program, (Microinstruction){.a = 1, .mem = MEM_LOAD, .dest_kind = DEST_A, .dest = 2});
    emit(&program, (Microinstruction){.seq = SEQ_JUMP, .cond = COND_ALWAYS});
    Bench *b = &r->bench;
    pair_machine(b, &program, 9);
    ((Cpu *)b->cpu)->exec.a[1] = address;
    sound_write(b->devices, SOUND_MASTER, 0x8080);
    assert(sound_voice_write(b->devices, 0, VOICE_FREQ, 167392));
    assert(sound_voice_write(b->devices, 0, VOICE_PULSE_WIDTH, 0x800));
    assert(sound_voice_write(b->devices, 0, VOICE_SUSTAIN_RELEASE, 0xf0));
    assert(sound_voice_write(b->devices, 0, VOICE_VOLUME, LOW));
    assert(sound_voice_write(b->devices, 0, VOICE_PAN, 0));
    assert(sound_voice_write(b->devices, 0, VOICE_CONTROL, 0x41));
    /* Start in sustain so the first edge is audible without an attack ramp. */
    sound_write(b->devices, sound_voice_index(0) + VOICE_ENV, 255);
    sound_write(b->devices, sound_voice_index(0) + VOICE_STAGE, ENVELOPE_SUSTAIN);
}

static void start(Run *r, uint32_t slot, uint32_t lead)
{
    Bench *b = &r->bench;
    Cpu *cpu = b->cpu;
    uint32_t base = 0x1000 + 0x2000 * slot;
    for (uint32_t i = 0; i < CHANGES; i++) {
        uint8_t *q = b->ram + base + 16 * i;
        le_write(q, slot ? 0x20000000 : 0x20000005);
        le_write(q + 4, target(i) - lead);
        le_write(q + 8, slot ? 0x50000000 : 0x1005b414);
        le_write(q + 12, slot ? 0 : (i % 2 ? LOW : HIGH));
    }
    cpu->list.channels[slot].config = (ListConfig){
        .list_base = base,
        .list_count = CHANGES * 2 + 1,
        .authority = slot ? 0 : LIST_SOUND | 0x100,
    };
    ListDeviceView view = {.ram_bytes = CONS32_RAM_BYTES, .contract_9 = true};
    assert(list_control_access(&cpu->list, b->devices, &view, CONS32_BUS_WRITE,
                               LIST_CONTROL_BASE + 0x124 + 128 * slot, 1, 15,
                               CONS32_BUS_PROFILE_V5_1) == CONS32_BUS_READY);
    r->model.slot[slot] = (Slot){.action = slot ? SIGNAL : TIMED, .release = target(0) - lead};
}

static void compare(Run *r, uint32_t duration, uint32_t lead)
{
    Cpu *cpu = r->bench.cpu;
    Pair *p = &r->model;
    bool issued = cpu->bus.command != 0 && cpu->bus.waited == 0;
    pair_step(p, issued ? duration : 0);
    assert(cpu->refresh_age == p->age);
    for (uint32_t i = 0; i < 2; i++) {
        Slot *s = &p->slot[i];
        const ListChannel *ch = &cpu->list.channels[i];
        assert(ch->state != LIST_ERROR);
        if (s->action == OFF) {
            continue;
        }
        assert((ch->state == LIST_ARMED) == (s->state == ARMED));
        assert((ch->pc == 2 * (r->index[i] + 1)) == (s->state == DONE));
        if (s->state == DONE) {
            if (i == 1) {
                assert(s->completed == s->release && (ch->events & 1));
                r->signals++;
                cpu->list.channels[i].events &= ~1u;
            }
            uint32_t n = ++r->index[i];
            *s = (Slot){.action = n == CHANGES ? OFF : s->action, .release = target(n) - lead};
        }
    }
}

static void observe_audio(Run *r)
{
    int16_t pcm[2];
    uint8_t *devices = r->bench.devices;
    assert(cons32_audio_read(devices, pcm, 1) == 1);
    bool loud = abs(pcm[0]) >= 8000;
    if (loud != r->loud) {
        r->loud = loud;
        r->transitions++;
        r->misses += sound_pcm_sample(devices) != r->transitions * GAP;
    }
}

static void run_live(uint32_t address, uint32_t lead)
{
    Run r = {0};
    init_machine(&r, address);
    start(&r, 0, lead);
    start(&r, 1, lead);
    uint32_t duration = address == CONS32_ROM_BASE ? 3 : 2;
    for (uint32_t t = 1; t <= target(CHANGES); t++) {
        uint32_t words[8];
        bool mix = sound_pcm_due(r.bench.devices);
        uint32_t event = list_bench_step(&r.bench, words);
        assert(event != CONS32_TRAPPED && event != CONS32_IDLE);
        if (r.writes < CHANGES || r.signals < CHANGES) {
            compare(&r, duration, lead);
        }
        if (words[7] == 1 && words[5] == 1) {
            r.loads++;
        }
        if (words[7] == 1 && words[0] == CONS32_BUS_WRITE) {
            assert(words[1] == VOICE + 20 && words[5] == 2 && r.writes < CHANGES);
            uint32_t delay = t - (target(r.writes) - lead);
            assert(r.index[0] == r.writes + 1);
            r.max_delay = delay > r.max_delay ? delay : r.max_delay;
            r.writes++;
        }
        if (mix) {
            observe_audio(&r);
        }
    }
    assert(r.writes == CHANGES && r.transitions == CHANGES && r.signals == CHANGES);
    printf("live %s lead=%u loads=%u exact_signals=%u writes=%u worst=R+%u sample_misses=%u/%u\n",
           duration == 3 ? "ROM" : "RAM", lead, r.loads, r.signals, r.writes, r.max_delay, r.misses,
           r.transitions);
    bench_free(&r.bench);
}

/* Select a ROM issue just before R and align the refresh deadline with
 * its READY. Both list instructions are fetched through the actual bus. */
static void worst_alignment(void)
{
    for (uint32_t release = 128; release < 136; release++) {
        Run r = {0};
        init_machine(&r, CONS32_ROM_BASE);
        uint32_t lead = target(0) - release;
        start(&r, 0, lead);
        start(&r, 1, lead);
        Cpu *cpu = r.bench.cpu;
        for (uint32_t t = 1; t < release; t++) {
            list_bench_step(&r.bench, NULL);
            compare(&r, 3, lead);
        }
        if (cpu->bus.command != CONS32_BUS_READ || cpu->bus.waited != 0) {
            bench_free(&r.bench);
            continue;
        }
        assert(cpu->bus.address == CONS32_ROM_BASE && r.model.port.left == 3);
        cpu->refresh_age = REFRESH_DEADLINE - 3;
        r.model.age = cpu->refresh_age;
        uint32_t words[8];
        for (uint32_t i = 0; i < 12; i++) {
            list_bench_step(&r.bench, words);
            compare(&r, 3, lead);
            if (words[5] == 2 && words[0] == CONS32_BUS_WRITE && words[7] == 1) {
                assert(words[1] == VOICE + 20 && r.signals == 1 && r.index[0] == 1);
                printf("live forced refresh R=%u signal=%u write=%u delay=%u\n", release, release,
                       release + i, i);
                bench_free(&r.bench);
                return;
            }
        }
        bench_free(&r.bench);
        break;
    }
    fprintf(stderr, "No ROM and refresh witness in the reference run\n");
    exit(1);
}

void reference_runs(void)
{
    run_live(0x40, 12);
    run_live(CONS32_ROM_BASE, 12);
    run_live(0x40, 1);
    run_live(CONS32_ROM_BASE, 1);
    worst_alignment();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
