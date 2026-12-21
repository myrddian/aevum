/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>

#include "term.h"

/* TERM's wait between turns (archive/research/perf-log.md, "TERM", "Echo"). The main task blocks on its
 * window's port, so the desktop's post of a key wakes it at once; after pushing the key TERM yields
 * so its program can answer before TERM draws the echo. What the desktop
 * does not post, a console change or the program's end, a watcher thread finds: it polls them each
 * 10 ms, doubling to 40 ms after a quiet second (ruling R19), and wakes the main task with gui_wake.
 * It also wakes it every 250 ms for LIBKIT's timer and theme check. While a paste is typed, a step
 * is owed (kit_window_owed) or with no watcher, the main task sleeps its turn instead.
 *
 * The watcher posts only while the main task waits, and at most one wake at a time: awake is set by
 * whichever of them ends the wait, and posting while the watcher is between reading awake and its
 * post. The main task, once awake, waits out a post under way and then drains its port, so LIBKIT's
 * gui_poll, which would take a wake for an error, never meets one. */

#define TERM_QUIET_MS 1000 /* with no console change for this long ... */
#define TERM_NAP_MS 40     /* ... the watcher's sleep doubles up to this (ruling R19) */
#define TERM_TIMER_MS 250  /* the longest the main task waits: LIBKIT's timer, whose theme check is a
                           * call to the desktop, best made off the path of a key */
#define TERM_WAKE_WORDS 16 /* more than a port holds (PORT_DEPTH) */

static struct {
    GuiWindow *gui;
    int32_t console, child, main;
    volatile int32_t watcher; /* the thread's id, or 0 for none */
    volatile uint32_t seen;   /* ConChanged as the main task last read it */
    volatile uint32_t ran;    /* when the main task last waited */
    volatile bool ended;      /* the main task has seen the program end */
    volatile bool awake;
    volatile bool posting;
} wake;

static bool alive(void)
{
    KTaskInfo info;

    return TaskInfo(wake.child, &info) == 0 && info.state != TASK_FREE && info.parent == wake.main;
}

static void post(void)
{
    wake.posting = true;
    if (!wake.awake) {
        wake.awake = true;
        gui_wake(wake.gui);
    }
    wake.posting = false;
}

/* The next sleep: TERM's turn while the console changes, doubling to TERM_NAP_MS after a quiet
 * second, so an idle TERM costs a full-screen program little. */
static int32_t nap(bool busy, int32_t *quiet, int32_t sleep)
{
    *quiet = busy ? 0 : *quiet + sleep;
    if (busy || *quiet < TERM_QUIET_MS) {
        return TERM_TURN_MS;
    }
    return sleep * 2 > TERM_NAP_MS ? TERM_NAP_MS : sleep * 2;
}

static void watch(void)
{
    int32_t quiet = 0;
    int32_t sleep = TERM_TURN_MS;
    uint32_t last = ConChanged(wake.console);

    for (;;) {
        TaskSleep((uint32_t)sleep);
        /* A pending wake or a task already servicing its window cannot
         * accept another wake. Check the console on the next idle poll. */
        if (wake.awake) {
            continue;
        }
        uint32_t now = ConChanged(wake.console);
        sleep = nap(now != last, &quiet, sleep);
        last = now;
        /* Count the interval from when TERM finished processing, not just
         * from when it woke. Repeated writes can otherwise fill every turn. */
        uint32_t age = TimeMs() - wake.ran;
        if (age >= TERM_TIMER_MS || (now != wake.seen && age > TERM_TURN_MS) || (!wake.ended && !alive())) {
            post();
        }
    }
}

void term_wait_start(KitWindow *kw, int32_t console, int32_t child)
{
    wake.gui = kit_window_gui(kw);
    wake.console = console;
    wake.child = child;
    wake.main = TaskId();
    wake.awake = true;
    wake.ran = TimeMs();
    int32_t id = TaskSpawnFn(watch, GUI_TERM_WATCHER, TASK_INTERACTIVE, 1);
    wake.watcher = id > 0 ? id : 0;
}

void term_wait_stop(void)
{
    if (wake.watcher > 0) {
        TaskKill(wake.watcher);
        wake.watcher = 0;
    }
}

/* Takes what waits in the port: the desktop's words go to the window, wakes are dropped. */
static void drain(KitWindow *kw, uint32_t first, bool have)
{
    uint32_t words[TERM_WAKE_WORDS];
    int32_t count = 0;
    int32_t got = 1;

    if (have) {
        words[count++] = first;
    }
    while (count < TERM_WAKE_WORDS && got >= 0) {
        got = gui_receive(wake.gui, &words[count], false);
        if (got > 0) {
            count++;
        } else if (got == 0) {
            break; /* empty, or the one wake: what follows it is the desktop's, for kit_window_step */
        }
    }
    kit_window_inputs(kw, words, count);
}

/* run() checked the child before stepping the window. The watcher checks
 * it again on its next poll, including an exit racing this wait. */
void term_wait(KitWindow *kw, TermView *view, int32_t *sleep, int32_t *quiet)
{
    uint32_t word = 0;
    int32_t got = 0;

    if (wake.watcher <= 0 || view->paste.at < view->paste.size || kit_window_owed(kw)) {
        bool busy = ConChanged(view->console) != view->since || view->input ||
                    view->paste.at < view->paste.size;
        view->input = false;
        *sleep = nap(busy, quiet, *sleep);
        TaskSleep((uint32_t)*sleep);
        return;
    }
    wake.seen = view->since;
    wake.ended = view->done;
    wake.ran = TimeMs();
    wake.awake = false;
    got = gui_receive(wake.gui, &word, true);
    wake.awake = true;
    while (wake.posting) {
        TaskYield(); /* the watcher read awake before it was set: its wake lands before the drain */
    }
    if (got >= 0) {
        drain(kw, word, got > 0);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
