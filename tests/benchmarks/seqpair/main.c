/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "pair.h"

#include "refresh.h"
#include <assert.h>
#include <stdio.h>

enum { AGES = REFRESH_DEADLINE + 3, WINDOW = 12, COLD_RUN = 512 };

typedef struct {
    uint32_t trials, missed, worst, hist[WINDOW];
} Sweep;

static Slot armed(Action action, uint32_t release)
{
    return (Slot){.action = action, .state = ARMED, .release = release};
}

/* One abstract initial state per possible number of response edges left.
 * A RAM read and write cost the same, but leave different COPY state. */
static void release_case(Sweep *out, uint32_t slot, Port port, uint32_t age, uint32_t duration)
{
    Pair p = {.age = age, .port = port, .reserved = true, .last_release = 1};
    p.slot[slot] = armed(TIMED, 1);
    Slot *other = &p.slot[slot ^ 1];
    bool copy = port.beat == READ_WORD || port.beat == WRITE_WORD;
    *other = copy ? (Slot){.action = COPY, .held = port.beat == WRITE_WORD} : armed(SIGNAL, 1);
    for (uint32_t edge = 0; edge < WINDOW; edge++) {
        pair_step(&p, duration);
    }
    if (copy) {
        assert(other->progress == (port.beat == WRITE_WORD));
        assert(other->held == (port.beat == READ_WORD));
    } else {
        assert(other->completed == 1);
    }
    out->trials++;
    uint32_t finish = p.slot[slot].completed;
    if (!finish) {
        out->missed++;
        return;
    }
    uint32_t delay = finish - 1;
    out->hist[delay]++;
    if (delay > out->worst) {
        out->worst = delay;
    }
}

static void sweep(Beat beat, uint32_t first, uint32_t last, const char *name)
{
    Sweep out = {0};
    for (uint32_t age = 0; age < AGES; age++) {
        for (uint32_t i = 0; i < 2; i++) {
            for (uint32_t left = first; left <= last; left++) {
                for (uint32_t cpu = 1; cpu <= 3; cpu++) {
                    release_case(&out, i, (Port){beat, i ^ 1, left}, age, cpu);
                }
            }
        }
    }
    printf("armed %-10s trials=%u missed=%u worst=R+%u histogram", name, out.trials, out.missed,
           out.worst);
    for (uint32_t i = 0; i < WINDOW; i++) {
        if (out.hist[i]) {
            printf(" +%u=%u", i, out.hist[i]);
        }
    }
    puts("");
}

/* Two initially cold WAIT pairs, each with a two-word adjacent action.
 * Give both a distant deadline so the whole front end can be measured.
 * A continuously offered CPU request is accepted whenever arbitration allows. */
static Pair cold(uint32_t age, uint32_t cpu, uint32_t period, uint32_t phase, uint32_t slot)
{
    Pair p = {.age = age, .period = period, .boost_due = phase};
    p.slot[slot] = (Slot){.action = TIMED, .release = COLD_RUN};
    p.slot[slot ^ 1] = (Slot){.action = SIGNAL, .release = COLD_RUN};
    while (p.now < COLD_RUN + WINDOW - 1) {
        pair_step(&p, cpu);
    }
    return p;
}

static void startup(uint32_t cpu, uint32_t period)
{
    uint32_t cases = 0, armed_by = 0, missed = 0;
    uint64_t offered = 0, accepted = 0;
    for (uint32_t age = 0; age < AGES; age++) {
        Pair base = {.age = age};
        for (uint32_t i = 0; i < COLD_RUN + WINDOW - 1; i++) {
            pair_step(&base, cpu);
        }
        for (uint32_t phase = 1; phase <= (period ? period : 1); phase++) {
            for (uint32_t slot = 0; slot < 2; slot++) {
                Pair p = cold(age, cpu, period, phase, slot);
                cases++;
                offered += base.cpu_issues;
                accepted += p.cpu_issues;
                if (p.slot[slot].completed == 0 || p.slot[slot ^ 1].completed != COLD_RUN) {
                    missed++;
                }
                for (uint32_t i = 0; i < 2; i++) {
                    if (p.slot[i].armed > armed_by) {
                        armed_by = p.slot[i].armed;
                    }
                }
            }
        }
    }
    printf("cold cpu=%u boost=%u cases=%u incomplete=%u last_arm=%u cpu_issues=%llu/%llu\n", cpu,
           period, cases, missed, armed_by, (unsigned long long)accepted,
           (unsigned long long)offered);
}

static void controls(void)
{
    Pair p = {.slot = {armed(SIGNAL, 1), armed(URGENT, 1)}};
    for (uint32_t i = 0; i < 4096; i++) {
        pair_step(&p, 3);
    }
    printf("busy ROM signal=%u ordinary_MOVE=%u after=%u edges\n", p.slot[0].completed,
           p.slot[1].completed, p.now);
    Pair simultaneous = {.slot = {armed(SIGNAL, 12), armed(SIGNAL, 12)}};
    for (uint32_t i = 0; i < 12; i++) {
        pair_step(&simultaneous, 2);
    }
    printf("two local signals due=12 observed=%u,%u\n", simultaneous.slot[0].completed,
           simultaneous.slot[1].completed);
}

static void reservation(uint32_t start, uint32_t second)
{
    const char *states[] = {"cold", "armed", "done", "late", "overlap"};
    Pair p = {.slot = {{.action = TIMED, .release = 64},
                       {.action = TIMED, .release = second, .start = start}}};
    while (p.now < second + WINDOW) {
        bool load = p.now >= second - 2 && p.now < second + 2;
        pair_step(&p, load ? 3 : 0);
    }
    printf("two timed R=64,%u fetch_B=%u A=%s@%u B=%s@%u\n", second, start, states[p.slot[0].state],
           p.slot[0].completed, states[p.slot[1].state], p.slot[1].completed);
}

/* Start A already armed. B becomes runnable on the first edge after A's
 * write. The start is a fixture input. It consumes no CPU MMIO cycles. */
static void consecutive(uint32_t gap, uint32_t period)
{
    uint32_t cases = 0, delivered = 0, first_failed = 0, latest = 0;
    for (uint32_t age = 0; age < AGES; age++) {
        for (uint32_t cpu = 1; cpu <= 3; cpu++) {
            for (uint32_t phase = 1; phase <= (period ? period : 1); phase++) {
                Pair p = {.age = age,
                          .period = period,
                          .boost_due = phase,
                          .reserved = true,
                          .last_release = 1};
                p.slot[0] = armed(TIMED, 1);
                while (p.now < gap + WINDOW) {
                    if (p.slot[0].state == DONE && p.slot[1].action == OFF) {
                        p.slot[1] = (Slot){.action = TIMED, .release = gap + 1};
                        p.boost_due = p.now + phase;
                    }
                    pair_step(&p, cpu);
                }
                cases++;
                first_failed += p.slot[0].completed == 0 || p.slot[0].completed > WINDOW;
                delivered += p.slot[1].completed != 0;
                if (p.slot[1].armed > latest) {
                    latest = p.slot[1].armed;
                }
            }
        }
    }
    printf("serial reservations gap=%u boost=%u A_missed=%u B_done=%u/%u B_last_arm=%u\n", gap,
           period, first_failed, delivered, cases, latest);
}

int main(void)
{
    reference_runs();
    cancellation_runs();
    sweep(NONE, 0, 0, "idle");
    sweep(CPU_BEAT, 1, 3, "CPU");
    sweep(READ_WORD, 1, 2, "COPY-read");
    sweep(WRITE_WORD, 1, 2, "COPY-write");
    controls();
    reservation(1, 128);
    reservation(66, 79);
    reservation(66, 80);
    reservation(70, 80);
    consecutive(96, 0);
    consecutive(16, 16);
    consecutive(96, 16);
    startup(0, 0);
    for (uint32_t cpu = 1; cpu <= 3; cpu++) {
        startup(cpu, 0);
        startup(cpu, 16);
    }
    search_startup();
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
