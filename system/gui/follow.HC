/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// InputFollow: the pixel window that got this turn's input runs now, and its requests are served, so
// what it draws in answer, a key's echo in TERM, is shown with this turn's frame rather than the next
// (docs/research/perf-log.md, "TERM", "Echo").
//
// The turn waits for the window at most FOLLOW_EDGES (10 ms), whatever any task does. The GUI yields
// only while exactly one other task at its priority or above is ready, and only when the next tick
// comes within the budget: that task then runs until it blocks or the tick ends its slice, and the
// tasks it wakes queue behind the GUI, so the GUI runs again by that tick. With two or more tasks
// ready, a busy program among them, the GUI does not follow at all. Between yields it serves its port,
// and while no task is ready it waits up to FOLLOW_SPIN for one, as TERM naps while its program echoes.

#define FOLLOW_EDGES 160000 // 10 ms, a tick
#define FOLLOW_SPIN 8000    // 0.5 ms with nothing ready and nothing served
#define INFO_TASKS 0x3FFF0C // the info block's task table address (spec/abi/kernel-v1.md#info-block)
#define TASK_ENTRY_WORDS 16 // a task table entry is 64 bytes: id, state, priority, ...

// The tasks other than the GUI, at its priority or above, ready to run, read from the task table.
static I32 ReadyOthers()
{
    U32 *table = *(U32 **)INFO_TASKS;
    I32 self = TaskId();
    I32 ready = 0;

    for (I32 id = 1; id < PANE_TASKS; id++) {
        U32 *e = table + id * TASK_ENTRY_WORDS;
        if (id != self && e[1] == TASK_READY && e[2] <= TASK_INTERACTIVE) {
            ready++;
        }
    }
    return ready;
}

static U0 InputFollow(class GuiState *g)
{
    U32 start = TimeEdges();
    U32 progress = start;

    if (follow_task > 0 && ReadyOthers() == 1) {
        while (TimeEdges() - start < FOLLOW_EDGES) {
            I32 ready = ReadyOthers();
            if (ready > 1) {
                break;
            }
            if (ready == 1) {
                if (TimeEdges() - start + *CONS32_TIMER_REMAINING(0) > FOLLOW_EDGES) {
                    break;
                }
                TaskYield();
                progress = TimeEdges();
            } else if (ServiceDrain(g)) {
                progress = TimeEdges();
            } else if (TimeEdges() - progress >= FOLLOW_SPIN) {
                break;
            }
        }
    }
    follow_task = 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
