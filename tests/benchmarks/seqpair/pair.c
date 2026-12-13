/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "pair.h"

#include "refresh.h"

/* The last of four RAM words supplies the adjacent operand. One shared
 * decoder can only arm one new action per edge. The comparator and sticky
 * event bits stay live while the other context owns the transfer path. */
static void arm(Pair *p, Slot *s)
{
    if (p->now > s->release || (s->action == TIMED && p->now == s->release)) {
        s->state = LATE;
        return;
    }
    if (s->action == TIMED) {
        if (p->reserved || (p->last_release && s->release < p->last_release + 16)) {
            s->state = OVERLAP;
            return;
        }
        p->reserved = true;
        p->last_release = s->release;
    }
    s->armed = p->now;
    s->state = ARMED;
}

static void reply(Pair *p)
{
    Slot *s = &p->slot[p->port.owner];
    switch (p->port.beat) {
    case FETCH:
        s->fetched++;
        if (s->fetched == 4) {
            arm(p, s);
        }
        break;
    case MOVE:
        if (s->action == TIMED) {
            p->reserved = false;
        }
        s->state = DONE;
        s->completed = p->now;
        break;
    case READ_WORD:
        s->held = true;
        break;
    case WRITE_WORD:
        s->held = false;
        s->progress++;
        break;
    default:
        break;
    }
    p->port = (Port){0};
}

/* One outstanding peripheral write. A generic WAIT promotes a MOVE
 * after its local decode. Unlike a reservation it cannot deny CPU data. */
static int pending(const Pair *p, Action action)
{
    for (int i = 0; i < 2; i++) {
        const Slot *s = &p->slot[i];
        if (s->action == action && s->state == ARMED &&
            p->now >= s->release + (action == URGENT ? 2u : 0u)) {
            return i;
        }
    }
    return -1;
}

static bool normal(Pair *p, bool boost)
{
    for (uint32_t n = 0; n < 2; n++) {
        uint32_t i = p->turn ^ n;
        Slot *s = &p->slot[i];
        if (s->start > p->now || s->state != COLD || s->action == OFF ||
            (boost && s->action == COPY)) {
            continue;
        }
        Beat beat = s->action == COPY ? (s->held ? WRITE_WORD : READ_WORD) : FETCH;
        p->port = (Port){beat, i, 2};
        if (n != 0) {
            p->turn = i;
            p->grants = 0;
        }
        if (++p->grants == 8) {
            p->turn ^= 1;
            p->grants = 0;
        }
        /* A free instruction read restarts the same starvation timer. */
        if (beat == FETCH) {
            p->boosts += boost;
            p->boost_due = p->now + p->period;
        }
        return true;
    }
    return false;
}

static void arbitrate(Pair *p, uint32_t cpu_duration, Beat previous)
{
    bool presented = previous != NONE;
    int timed = pending(p, TIMED);
    int urgent = pending(p, URGENT);
    bool idle = !presented && cpu_duration == 0 && timed < 0 && urgent < 0;
    /* The live C refresh gate sees a non-READY prefetch as busy even
     * when CPU execution subsequently discards it on this edge. */
    if ((previous != DROPPED && p->age >= REFRESH_DEADLINE) || (idle && p->age >= REFRESH_MIN)) {
        p->age = 0;
        p->refreshes++;
    } else if (timed >= 0) {
        p->port = (Port){MOVE, (uint32_t)timed, 1};
    } else if (!idle && p->period && p->now >= p->boost_due && normal(p, true)) {
        /* Experiment only: permit one WAIT-pair fetch ahead of a new CPU issue. */
        return;
    } else if (cpu_duration != 0) {
        p->port = (Port){CPU_BEAT, 0, cpu_duration};
        p->cpu_issues++;
    } else if (urgent >= 0) {
        p->port = (Port){MOVE, (uint32_t)urgent, 1};
    } else if (!presented) {
        normal(p, false);
    }
}

void pair_step(Pair *p, uint32_t cpu_duration)
{
    p->now++;
    p->age++;
    Beat previous = p->port.beat;
    if (previous != NONE && --p->port.left == 0) {
        reply(p);
    }
    if (p->port.beat == NONE) {
        arbitrate(p, cpu_duration, previous);
    }
    for (uint32_t i = 0; i < 2; i++) {
        Slot *s = &p->slot[i];
        if (s->state == ARMED && s->action == SIGNAL && s->release == p->now) {
            s->completed = p->now;
            s->state = DONE;
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
