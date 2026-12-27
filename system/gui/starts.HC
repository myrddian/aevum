/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The programs the desktop started whose windows have not come: console windows (term_open.HC), About,
// Logo and the desktop's program and sprite objects. A window is known by its task or one that started
// that, as MUSIC's is. The bar says why when a program ends without one, whatever it shows by then:
// that no kernel port or shared block is left for a window, which the client finds before it asks the
// desktop, or only that it ended. When the desktop refused the window it has said so.

#define STARTS_MAX GUI_PANES_MAX
#define GUI_MUSIC "/BIN/MUSIC"

class Start {
    I32 task; // or 0
    Bool may_end; // it is no fault when it ends well without a window: not every object opens one
    U8 path[GUI_PATH_MAX];
};

static class Start starts[STARTS_MAX];
static I32 start_count;

static U0 StartForget(class Start *s)
{
    if (s->task) {
        s->task = 0;
        start_count--;
    }
}

// Notes that task, just started from path, is to open a window. An entry with its id is an ended
// program's, whose id it took. With every entry taken it is not noted.
static U0 StartAdd(I32 task, U8 *path, Bool may_end)
{
    I32 slot = -1;

    for (I32 i = 0; i < STARTS_MAX; i++) {
        if (starts[i].task == task) {
            StartForget(&starts[i]);
        }
        if (!starts[i].task) {
            slot = i;
        }
    }
    if (task > 0 && slot >= 0) {
        starts[slot].task = task;
        starts[slot].may_end = may_end;
        strncpy(starts[slot].path, path, GUI_PATH_MAX - 1);
        start_count++;
    }
}

// The window of task, or of a task it started, has come or been refused, or is not wanted: nothing
// more is to be said of it. Returns whether it was one the desktop started and waited for.
static Bool StartDone(I32 task)
{
    KTaskInfo info;
    Bool found = false;

    for (I32 depth = 0; depth < PANE_TASKS && task > 1 && start_count; depth++) {
        for (I32 i = 0; i < STARTS_MAX; i++) {
            if (starts[i].task == task) {
                StartForget(&starts[i]);
                found = true;
            }
        }
        if (TaskInfo(task, &info) != 0) {
            break;
        }
        task = info.parent;
    }
    return found;
}

// Whether a program that needs ports kernel ports and a shared block cannot get them now. One that
// ended for want of them has given back what it had, so this asks for all it needs.
static Bool StartLacks(I32 ports)
{
    I32 port[2];
    I32 got = 0;
    I32 block = ShmCreate(4);

    while (got < ports && (port[got] = PortCreate(NULL)) >= 0) {
        got++;
    }
    for (I32 i = 0; i < got; i++) {
        PortClose(port[i]);
    }
    if (block >= 0) {
        ShmClose(block);
    }
    return got < ports || block == KERR_NO_SPACE;
}

// Whether s has ended, and well says whether with exit code 0, or that its code is gone, another
// program having taken its id. The lock keeps its id from being used
// again between the two calls: TaskWait returns at once for a task that has ended.
static Bool StartEnded(class Start *s, Bool *well)
{
    KTaskInfo info;

    ProgramLock();
    I32 status = TaskInfo(s->task, &info);
    *well = status != KERR_NOT_FOUND || TaskWait(s->task) == 0;
    ProgramUnlock();
    return status != 0 || info.parent != TaskId();
}

// Each turn: says why each program that has ended without a window has none.
static U0 StartCheck(class GuiState *g)
{
    Bool well;

    for (I32 i = 0; i < STARTS_MAX && start_count; i++) {
        class Start *s = &starts[i];
        if (!s->task || !StartEnded(s, &well)) {
            continue;
        }
        StartForget(s);
        if (well && s->may_end) {
            continue;
        }
        // MUSIC has a port of its own beside its window's.
        if (StartLacks(CompleteSame(s->path, GUI_MUSIC, sizeof(GUI_MUSIC)) ? 2 : 1)) {
            CmdlineMessage(g, "No room for another window. Close one first", "");
        } else {
            CmdlineMessage(g, "ended without a window: ", s->path);
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
