/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "pair.h"

#include "cancel.h"
#include "cons32_machine.h"
#include "list_bus.h"
#include "refresh.h"
#include "sequencer.h"
#include "sound_internal.h"

#include <stdio.h>

/* Feed the two-list timing model from a live machine. Only physical port
 * occupancy crosses the boundary. No guest RAM, sound or IRQ injection. */
enum { EDGES = 8000000, PRIORITY = 16, EARLY = 1400, MIX_LEAD = 12 };
typedef struct {
    uint32_t native, issues, jobs, missed, p99, worst, writes, latest;
    uint32_t reads, priority, displaced, held, timed, late_refresh, max_age, active, corrected;
} Result;

typedef struct {
    Cpu *cpu;
    uint8_t *ram, *devices;
    const uint8_t *rom;
    uint32_t bytes;
    Pair p;
    Result *out;
    uint32_t mix_phase, index, start, gap, lead, hist[EARLY + 1];
    uint32_t guard;
    bool prior;
    Cpu probe;
} Run;

static void schedule(Run *r)
{
    r->index += r->gap;
    uint64_t ticks = (uint64_t)r->index * SOUND_CLOCK_RATE - r->mix_phase;
    uint32_t mix = (uint32_t)((ticks + CONS32_SAMPLE_RATE - 1) / CONS32_SAMPLE_RATE);
    r->start = mix < MIX_LEAD + r->lead ? EDGES : mix - MIX_LEAD - r->lead;
}

static void start(Run *r)
{
    Pair *p = &r->p;
    p->slot[0] = (Slot){.action = SIGNAL, .release = p->now + r->lead};
    p->slot[1] = (Slot){.action = TIMED, .release = p->now + r->lead};
    p->boost_due = p->now + p->period;
    r->out->jobs++;
    schedule(r);
}

static void account(Run *r)
{
    const Slot *a = &r->p.slot[0], *b = &r->p.slot[1];
    Result *out = r->out;
    if (b->completed) {
        out->writes++;
        uint32_t delay = b->completed - b->release;
        if (delay > out->latest) {
            out->latest = delay;
        }
    }
    if (a->completed != a->release || !b->completed) {
        out->missed++;
        return;
    }
    uint32_t last = a->armed > b->armed ? a->armed : b->armed;
    uint32_t prep = last - (a->release - r->lead);
    r->hist[prep]++;
    if (prep > out->worst) {
        out->worst = prep;
    }
}

/* CPU issue may coincide with a final response. Keep the latch through
 * earlier response edges. Never deny an existing transaction its reply. */
static bool inhibit(const Pair *p)
{
    if (p->port.beat == FETCH && p->port.left > 1) {
        return true;
    }
    for (uint32_t i = 0; i < 2; i++) {
        const Slot *s = &p->slot[i];
        if (p->port.beat != MOVE && s->action == TIMED && s->state == ARMED &&
            s->release <= p->now + 1) {
            return true;
        }
        if ((s->action == SIGNAL || s->action == TIMED) && s->state == COLD && p->period &&
            p->boost_due <= p->now + 1) {
            return true;
        }
    }
    return false;
}

/* Count actual conflicts including prefetch. Replay just the CPU transition
 * without our denial on a private copy, using the identical device reply and
 * sampled IRQ. The control store and dispatch table are constant. */
static bool wanted(Run *r, uint64_t reply)
{
    Cpu *probe = &r->probe;
    probe->exec.irq = r->cpu->exec.irq;
    cons32_sequencer_edge(probe, reply);
    return probe->bus.command && probe->bus.waited == 0;
}

static void record(Run *r, bool dropped, bool blocked, uint32_t boosts)
{
    const Pair *p = &r->p;
    Result *out = r->out;
    out->late_refresh += dropped && p->age >= REFRESH_DEADLINE;
    if (p->age > out->max_age) {
        out->max_age = p->age;
    }
    out->reads += p->port.beat == FETCH && p->port.left == 2;
    out->displaced += blocked && p->boosts != boosts;
    out->timed += blocked && p->port.beat == MOVE;
    out->held += blocked && p->port.beat == FETCH && p->port.left == 1;
}

static void prepare(Run *r, bool gate, bool virtual_port)
{
    Cpu *cpu = r->cpu;
    const Pair *p = &r->p;
    if (gate) {
        r->probe.exec = cpu->exec;
        r->probe.stack = cpu->stack;
        r->probe.fetch = cpu->fetch;
        r->probe.bus = cpu->bus;
        cpu->list_bus.deny = BUS_DENY_OWN | BUS_DENY_PREFETCH;
    }
    /* The CPU cannot see a shadow presentation. Suppress provisional
     * refresh when the port stays busy or a free edge is in doubt.
     * pair_step settles the combined refresh age below. */
    bool held = virtual_port && p->port.left > 1;
    if (held || ((virtual_port || gate) && p->age + 1 < REFRESH_DEADLINE)) {
        cpu->refresh_age = 0;
    }
}

static bool advance(Run *r)
{
    Cpu *cpu = r->cpu;
    Pair *p = &r->p;
    bool gate = inhibit(p);
    bool virtual_port = p->port.beat == FETCH || p->port.beat == MOVE;
    bool pending = guard_pending(cpu, r->guard);
    prepare(r, gate, virtual_port);
    if (space_read(cpu, r->bytes, r->guard, &r->prior) || pending) {
        cpu->list_bus.deny |= BUS_DENY_PREFETCH;
    }
    r->out->active += cpu->exec.phase != CONS32_INTERRUPT_WAIT || cons32_devices_irq(r->devices);
    uint32_t words[8];
    uint32_t event = cons32_machine_step(cpu, r->ram, r->rom, r->bytes, r->devices, words);
    cpu->list_bus.deny = 0;
    if (event == CONS32_IDLE || event == CONS32_TRAPPED || list_active(&cpu->list) ||
        list_bus_occupied(cpu) || words[5] > 1) {
        fprintf(stderr, "Guest stopped or requires its own list port at edge %u\n", p->now + 1);
        return false;
    }
    bool corrected = guard_settle(cpu, pending);
    r->out->corrected += corrected;
    uint64_t reply = ((uint64_t)words[7] << 32) | words[6];
    bool dropped = false;
    if (words[0]) {
        if (virtual_port) {
            return false;
        }
        /* A branch can discard an unfinished prefetch and issue a
         * different read on the same edge. Only a retained beat waits. */
        bool retained = cpu->bus.command && cpu->bus.waited != 0;
        dropped = !corrected && !retained && !(reply & CONS32_BUS_READY);
        p->port = (Port){dropped ? DROPPED : CPU_BEAT, 0, retained ? 2u : 1u};
    }
    bool issued = cpu->bus.command && cpu->bus.waited == 0;
    bool blocked = gate && (dropped || p->age + 1 < REFRESH_DEADLINE) && wanted(r, reply);
    uint32_t boosts = p->boosts, issues = p->cpu_issues;
    pair_step(p, issued || blocked);
    if (!gate && !virtual_port && cpu->refresh_age != p->age) {
        return false;
    }
    cpu->refresh_age = p->age;
    if (issued != (p->cpu_issues != issues)) {
        return false;
    }
    record(r, dropped, blocked, boosts);
    return true;
}

/* A fixed guest-clock interval and identical initial guest state per run.
 * Mode 0 is stock, 1 scavenges only and 16 enables the fallback. */
uint32_t cons32_seqload_run(Cpu *cpu, uint8_t *ram, const uint8_t *rom, uint32_t bytes,
                            uint8_t *devices, uint32_t mode, uint32_t gap, uint32_t lead,
                            uint32_t guard, Result *out)
{
    if ((gap != 1 && gap != 4) || lead > EARLY ||
        lead + MIX_LEAD + 2 >= gap * (SOUND_CLOCK_RATE / CONS32_SAMPLE_RATE) ||
        !cpu->bus_contract_9 || list_active(&cpu->list) || list_bus_occupied(cpu)) {
        return 0;
    }
    Run r = {.cpu = cpu, .ram = ram, .rom = rom, .bytes = bytes, .devices = devices, .out = out};
    r.guard = guard;
    r.gap = gap;
    r.lead = lead;
    r.probe = *cpu;
    r.p.age = cpu->refresh_age;
    r.p.period = mode == PRIORITY ? PRIORITY : 0;
    uint64_t before = cpu->fetch.native_count;
    r.mix_phase = sound_read(devices, SOUND_ACCUMULATOR);
    schedule(&r);
    if (r.start == EDGES) {
        schedule(&r);
    }
    while (r.p.now < EDGES) {
        if (mode && r.p.now == r.start && r.start + r.lead + MIX_LEAD <= EDGES) {
            if (r.p.port.beat == FETCH || r.p.port.beat == MOVE || r.p.reserved) {
                return 0;
            }
            start(&r);
        }
        if (!advance(&r)) {
            fprintf(stderr, "Bus mismatch at edge %u\n", r.p.now);
            return 0;
        }
        if (mode && r.p.slot[0].action && r.p.now == r.p.slot[0].release + MIX_LEAD - 1) {
            account(&r);
            /* Retire the fixture at the end of its service window. Let a
             * final outstanding RAM read drain without issuing more. */
            r.p.slot[0] = (Slot){0};
            r.p.slot[1] = (Slot){0};
        }
    }
    out->native = (uint32_t)(cpu->fetch.native_count - before);
    out->issues = r.p.cpu_issues;
    out->priority = r.p.boosts;
    uint32_t rank = ((out->jobs - out->missed) * 99 + 99) / 100;
    for (uint32_t i = 0; i <= r.lead && rank; i++) {
        if (r.hist[i] >= rank) {
            out->p99 = i;
            break;
        }
        rank -= r.hist[i];
    }
    return 1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
