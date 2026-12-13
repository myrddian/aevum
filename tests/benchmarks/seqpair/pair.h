/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef SEQ_PAIR_H
#define SEQ_PAIR_H

#include <stdbool.h>
#include <stdint.h>

/* Timing only. A job supplies a valid WAIT and its adjacent action, or
 * a stream of RAM COPY beats. Edge numbers begin at one. */
typedef enum { OFF, SIGNAL, TIMED, URGENT, COPY } Action;
typedef enum { NONE, CPU_BEAT, DROPPED, FETCH, READ_WORD, WRITE_WORD, MOVE } Beat;
typedef enum { COLD, ARMED, DONE, LATE, OVERLAP } State;

typedef struct {
    Action action;
    State state;
    uint32_t start, release, fetched, armed, completed, progress;
    bool held;
} Slot;

typedef struct {
    Beat beat;
    uint32_t owner, left;
} Port;

typedef struct {
    Slot slot[2];
    Port port;
    uint32_t now, age, turn, grants, cpu_issues, refreshes;
    uint32_t period, boost_due, boosts;
    uint32_t last_release;
    bool reserved;
} Pair;

void pair_step(Pair *p, uint32_t cpu_duration);
void reference_runs(void);
void cancellation_runs(void);
void refresh_windows(const bool *reads, uint32_t edges, uint32_t guard);
void search_startup(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
