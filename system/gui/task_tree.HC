/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Task trees: ending a task and every task it started, and theirs. The kernel has no call that
// lists a console's tasks, so they are found through the task table's parent field, which a task
// keeps after its parent has ended, so an ended root still leads to them.
//
// A TERM the desktop started (ruling R11) gets its program's tree ended here when TERM itself ends
// without ending it, killed or crashed: the kernel frees TERM's console with TERM and moves those
// tasks to console 1, where a SHELL that resumes after a run could take the session's keyboard
// with TaskForeground (ADR 0027's orphan item). A TERM that ends on its own ends them first
// (system/term/term.c). TERM's own id is never used to find them, since it may be reused once
// TERM has ended: the pane records TERM's program, its one direct child, by id and name while
// TERM runs (TermTreeNote), and the tree is ended from it, only while that id still names the
// same task, or no task. TermTreeTurn looks each turn, so the tasks spend at most a turn on
// console 1 rather than the second ClientCheck takes. A TERM started by hand from a SHELL is not
// covered (the design's Anti-goals, ruling R11).

#define PANE_TASKS 64 // the task table's entries (spec/abi/kernel-v1.md#task-table)
#define TERM_NAME "TERM"
// Past a TERM's entry, the start of its code block: TERM's code, where its watcher starts, is under
// 128 KiB, and its code block (code, data and bss) is longer, so no other program starts this close.
#define TERM_THREAD_SPAN 0x20000

static I32 ClientPort(U32 task);

// Kills root's descendants, and root too when with_root is set.
static U0 TaskTreeKill(I32 root, Bool with_root)
{
    Bool tree[PANE_TASKS];
    KTaskInfo info;
    Bool grew = true;
    I32 id;

    if (root <= 1 || root >= PANE_TASKS) {
        return;
    }
    memset(tree, 0, sizeof(tree));
    tree[root] = true;
    while (grew) {
        grew = false;
        for (id = 2; id < PANE_TASKS; id++) {
            if (!tree[id] && TaskInfo(id, &info) == 0 && info.state != TASK_FREE &&
                info.parent >= 0 && info.parent < PANE_TASKS && tree[info.parent]) {
                tree[id] = true;
                grew = true;
            }
        }
    }
    for (id = 2; id < PANE_TASKS; id++) {
        if (tree[id] && (id != root || with_root)) {
            TaskKill(id);
        }
    }
}

// Whether task is a live TERM the GUI started.
static Bool TermLive(I32 task)
{
    KTaskInfo info;

    return task > 1 && TaskInfo(task, &info) == 0 && info.state != TASK_FREE && info.parent == TaskId() &&
           strncmp(info.name, TERM_NAME, TASK_NAME_SIZE) == 0;
}

// Marks shared pane p, whose window task opened, as a desktop-started TERM's.
static U0 TermTreeAdopt(class Pane *p, I32 task)
{
    p->tree_task = TermLive(task) ? task : 0;
    p->tree_child = 0;
}

// Whether child, a task TERM started, is TERM's watcher thread: so named, and starting inside TERM's own
// code block, where no program TERM runs can start (a program starts at its own block's first byte).
static Bool TermThread(KTaskInfo *child, U32 term_entry)
{
    return strncmp(child->name, GUI_TERM_WATCHER, TASK_NAME_SIZE) == 0 && child->entry > term_entry &&
           child->entry - term_entry < TERM_THREAD_SPAN;
}

// Records TERM's program, the first live task whose parent is TERM but its watcher thread, while TERM
// is live and its mailbox is still this window's, so a TERM that took an ended one's id is never taken
// for it.
static U0 TermTreeNote(class Pane *p)
{
    KTaskInfo info;
    KTaskInfo term;
    I32 id;

    if (!p->tree_task || p->tree_child || !TermLive(p->tree_task) || ClientPort(p->tree_task) != p->events ||
        TaskInfo(p->tree_task, &term) != 0) {
        return;
    }
    for (id = 2; id < PANE_TASKS; id++) {
        if (TaskInfo(id, &info) == 0 && info.state != TASK_FREE && info.parent == p->tree_task &&
            !TermThread(&info, term.entry)) {
            p->tree_child = id;
            memcpy(p->tree_name, info.name, TASK_NAME_SIZE);
            return;
        }
    }
}

// Ends the recorded program's tree once its TERM has ended, and forgets both, so that a later TERM
// with the same id is never recorded for this window. full also asks TERM's mailbox, so that an id
// a new TERM took at once is not taken for the old one.
static U0 TermTreeEnd(class Pane *p, Bool full)
{
    KTaskInfo info;
    I32 child = p->tree_child;
    I32 term = p->tree_task;

    if (!term || (TermLive(term) && (!full || ClientPort(term) == p->events))) {
        return;
    }
    p->tree_task = 0;
    p->tree_child = 0;
    if (!child) {
        return;
    }
    if (TaskInfo(child, &info) != 0 || info.state == TASK_FREE) {
        TaskTreeKill(child, false);
    } else if (info.parent == term && memcmp(info.name, p->tree_name, TASK_NAME_SIZE) == 0) {
        TaskTreeKill(child, true);
    }
}

// Each turn: records the programs of TERM windows and ends those whose TERM has ended.
static U0 TermTreeTurn(class GuiState *g)
{
    I32 i;

    for (i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED && p->tree_task) {
            TermTreeNote(p);
            TermTreeEnd(p, false);
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
