/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "pair.h"

#include "refresh.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

/* Before either deadline, the eight instruction reads have a fixed order:
 * four grants to each context, well inside the eight-grant visit limit.
 * Merge histories only when all inputs to the next arbitration agree. */
enum { MAX_PERIOD = 32, AGES = REFRESH_DEADLINE + 3, PORTS = 6, DISTANT = 512 };

typedef struct {
    uint16_t remaining[8][AGES][MAX_PERIOD + 1][PORTS];
    uint32_t states;
    bool bounded;
} Search;

static uint32_t port_key(Port port)
{
    assert(port.beat == NONE || port.beat == CPU_BEAT || port.beat == FETCH);
    return port.beat == FETCH ? 3 + port.left : port.left;
}

/* Include the live CPU's early prefetch discard. It can release the
 * latch for issue after the refresh gate has already seen a wait. */
static uint32_t choices(const Pair *p)
{
    return p->port.beat == CPU_BEAT && p->port.left > 1 ? 8 : 4;
}

static void offer(Pair *p, uint32_t choice)
{
    if (choice >= 4) {
        p->port = (Port){DROPPED, 0, 1};
    }
    pair_step(p, choice % 4);
}

/* Bus v9 requires a refresh by age 115. A new CPU access may
 * itself be discarded, so only prune irrevocably late arrivals. */
static bool possible(const Search *search, const Pair *p)
{
    if (!search->bounded || (p->age < AGES && p->age + p->port.left <= AGES)) {
        return true;
    }
    return p->port.beat == CPU_BEAT && p->age + 2 <= AGES;
}

static uint32_t latest(Search *search, const Pair *p)
{
    uint32_t fetched = p->slot[0].fetched + p->slot[1].fetched;
    if (fetched == 8) {
        assert(p->slot[0].state == ARMED && p->slot[1].state == ARMED);
        return 0;
    }
    assert(p->now < DISTANT);
    /* All overdue refresh ages force the same next eligible edge. */
    uint32_t age = search->bounded || p->age < REFRESH_DEADLINE ? p->age : REFRESH_DEADLINE;
    uint32_t due = p->boost_due > p->now ? p->boost_due - p->now : 0;
    uint16_t *result = &search->remaining[fetched][age][due][port_key(p->port)];
    if (*result == 0) {
        uint32_t maximum = 0;
        for (uint32_t cpu = 0; cpu < choices(p); cpu++) {
            Pair next = *p;
            offer(&next, cpu);
            if (!possible(search, &next)) {
                continue;
            }
            uint32_t ticks = 1 + latest(search, &next);
            if (ticks > maximum) {
                maximum = ticks;
            }
        }
        *result = (uint16_t)maximum;
        search->states++;
    }
    return *result;
}

/* Replay a worst path, this time with the timed action second. Compare
 * the last fetch returning ON the release edge and one edge earlier. */
static void witness(Search *search, Pair p, uint32_t worst)
{
    uint32_t discards = 0, maximum_age = p.age;
    Pair late = p;
    late.slot[1].release = worst;
    Pair safe = p;
    safe.slot[0].release = worst + 1;
    safe.slot[1].release = worst + 1;
    for (uint32_t t = 1; t <= worst; t++) {
        for (uint32_t cpu = 0; cpu < choices(&p); cpu++) {
            Pair next = p;
            offer(&next, cpu);
            if (!possible(search, &next)) {
                continue;
            }
            if (latest(search, &next) == worst - t) {
                discards += cpu >= 4;
                p = next;
                if (p.age > maximum_age) {
                    maximum_age = p.age;
                }
                offer(&late, cpu);
                offer(&safe, cpu);
                break;
            }
        }
        assert(p.now == t);
    }
    printf("witness P=%u prefetch_discards=%u maximum_age=%u\n", p.period, discards, maximum_age);
    assert(late.slot[1].state == LATE && safe.slot[1].armed == worst);
    for (uint32_t i = 0; i < 12; i++) {
        pair_step(&safe, 3);
    }
    assert(safe.slot[0].completed == worst + 1 && safe.slot[1].state == DONE);
}

static void search_period(uint32_t period, bool bounded)
{
    Search *search = calloc(1, sizeof *search);
    assert(search != NULL);
    search->bounded = bounded;
    Pair p = {
        .period = period,
        .slot = {{.action = SIGNAL, .release = DISTANT}, {.action = TIMED, .release = DISTANT}}};
    Pair initial = {0};
    uint32_t worst = 0;
    for (uint32_t age = 0; age < AGES; age++) {
        p.age = age;
        /* Start with any CPU residual that can respect the refresh ceiling. */
        for (uint32_t left = 0; left <= 3; left++) {
            p.port = (Port){left ? CPU_BEAT : NONE, 0, left};
            if (!possible(search, &p)) {
                continue;
            }
            for (uint32_t phase = 1; phase <= period; phase++) {
                p.boost_due = phase;
                uint32_t ticks = latest(search, &p);
                if (ticks > worst) {
                    worst = ticks;
                    initial = p;
                }
            }
        }
    }
    witness(search, initial, worst);
    printf("mixed CPU %s boost=%u states=%u latest_pair_arm=%u earliest_safe_release=%u\n",
           bounded ? "v9" : "unrestricted", period, search->states, worst, worst + 1);
    free(search);
}

void search_startup(void)
{
    search_period(8, true);
    search_period(16, true);
    search_period(16, false);
    search_period(32, true);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
