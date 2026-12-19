/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>
#include <string.h>

#include "term.h"

/* TERM [--classic] [program [args...]]: opens a LIBKIT window, makes a console the size of its
 * body, runs program (/BIN/SHELL by default) on it and shows it until the window closes, by its
 * close box or File's Close. When the program ends, the status line reads done and its exit code,
 * and the window stays. --classic starts it in the Classic font instead of Smooth, as View's
 * Classic switches it; View's Smooth switches back. Edit's Copy and Paste are also Ctrl+Shift+C and
 * Ctrl+Shift+V.
 *
 * TERM is often started by the desktop, and then runs on console 1, the GUI's own: it never reads
 * its own console, takes the foreground or prints there, but for a line on a failure, which lands
 * in the GUI's log.
 *
 * When TERM ends, it ends its program and every task that program started first, so that none
 * moves to console 1 when TERM's console is freed (ADR 0027's orphan item). A TERM that is killed or
 * crashes cannot: the desktop ends the tree of a TERM it started (system/gui/task_tree.HC). */

#define TERM_PROGRAM "/BIN/SHELL"
#define TERM_ARGS_MAX 256
#define TERM_TITLE_MAX 31 /* GUI_TITLE_BYTES less its NUL */
#define TERM_TASKS 64     /* the task table's entries (spec/abi/kernel-v1.md#task-table) */
#define TERM_TURN_MS 10
#define TERM_END_TURNS 100 /* at most 1 s spent waiting for killed tasks to end */

typedef struct {
    bool classic;
    const char *program;
    char args[TERM_ARGS_MAX];
} TermStart;

/* The arguments after --classic and the program, joined by spaces, as TaskRunWith takes them. */
static void parse(int argc, char **argv, TermStart *start)
{
    int i = 1;

    start->classic = argc > i && strcmp(argv[i], "--classic") == 0;
    i += start->classic ? 1 : 0;
    start->program = argc > i ? argv[i++] : TERM_PROGRAM;
    start->args[0] = 0;
    for (; i < argc; i++) {
        size_t used = strlen(start->args);
        if (used + 1 + strlen(argv[i]) >= TERM_ARGS_MAX) {
            break;
        }
        if (used) {
            start->args[used++] = ' ';
            start->args[used] = 0;
        }
        strcpy(start->args + used, argv[i]);
    }
}

static bool live_child(int32_t task, KTaskInfo *info)
{
    return TaskInfo(task, info) == 0 && info->state != TASK_FREE && info->parent == TaskId();
}

/* Kills child and every task it started, and theirs, found through the task table's parent field,
 * as the desktop's PaneTasksEnd does. A child that has ended still leads to the tasks it started,
 * which keep its id as their parent; an id that now names a task TERM did not start leads nowhere.
 * Then waits, a bounded time, for those inside a file call, which end when it completes. */
static void end_tree(int32_t child)
{
    bool tree[TERM_TASKS];
    KTaskInfo info;
    bool grew = true;
    bool reused = TaskInfo(child, &info) == 0 && info.state != TASK_FREE && info.parent != TaskId();

    memset(tree, 0, sizeof tree);
    tree[TaskId()] = true;
    if (child > 1 && child < TERM_TASKS && !reused) {
        tree[child] = true;
    }
    while (grew) {
        grew = false;
        for (int32_t id = 2; id < TERM_TASKS; id++) {
            if (!tree[id] && TaskInfo(id, &info) == 0 && info.state != TASK_FREE && info.parent >= 0 &&
                info.parent < TERM_TASKS && tree[info.parent]) {
                tree[id] = true;
                grew = true;
            }
        }
    }
    tree[TaskId()] = false;
    for (int32_t id = 2; id < TERM_TASKS; id++) {
        if (tree[id]) {
            TaskKill(id);
        }
    }
    int32_t turns = TERM_END_TURNS;
    for (int32_t id = 2; id < TERM_TASKS; id++) {
        while (tree[id] && turns > 0 && TaskInfo(id, &info) == 0 && info.state != TASK_FREE) {
            TaskSleep(TERM_TURN_MS);
            turns--;
        }
    }
}

/* The window's title: the program's path, cut to fit. */
static void title(const char *program, char out[TERM_TITLE_MAX + 1])
{
    strncpy(out, program, TERM_TITLE_MAX);
    out[TERM_TITLE_MAX] = 0;
}

/* Makes the console for the view's size, turns its history on before anything can scroll out, and
 * starts the program on it. Returns the child's task id, or a negative KERR with nothing left made.
 * A console with no history (ConScrollback's null) is shown live only. */
static int32_t start_program(KitWindow *kw, TermView *view, const TermStart *start)
{
    int32_t cols;
    int32_t rows;
    int32_t console;
    int32_t child;
    const ConHistory *history;

    term_view_size(view->base.area, &cols, &rows);
    console = ConCreate(cols, rows);
    if (console < 0) {
        return console;
    }
    history = ConScrollback(console);
    ConChildren(console);
    child = TaskRunWith(start->program, start->args[0] ? start->args : NULL, TASK_INTERACTIVE, 0);
    ConChildren(0);
    if (child < 0) {
        ConFree(console);
        return child;
    }
    term_view_attach(view, kw, console, cols, rows, history);
    return child;
}

void term_menu_send(KitWindow *kw, bool smooth)
{
    KitMenu *m = kit_menu_begin("Term");

    kit_menu_title(m, "&File");
    kit_menu_item(m, "Close", "", TERM_CMD_CLOSE, 0);
    kit_menu_title(m, "&Edit");
    kit_menu_item(m, "Copy", "Ctl+Shift+C", TERM_CMD_COPY, KIT_MENU_DISABLED);
    kit_menu_item(m, "Paste", "Ctl+Shift+V", TERM_CMD_PASTE, 0);
    kit_menu_title(m, "&View");
    kit_menu_item(m, "Smooth", "", TERM_CMD_SMOOTH, smooth ? KIT_MENU_CHECKED : 0);
    kit_menu_item(m, "Classic", "", TERM_CMD_CLASSIC, smooth ? 0 : KIT_MENU_CHECKED);
    kit_menu_send(kw, m);
}

/* The exit code of child, which has ended: its entry keeps it until the id is used again. An id
 * already used again by a task TERM did not start leaves it unknown, -1. */
static int32_t exit_code(int32_t child)
{
    KTaskInfo info;

    if (TaskInfo(child, &info) == 0 && info.state != TASK_FREE) {
        return -1;
    }
    return TaskWait(child);
}

/* Reads the console and steps the window until the window closes, by its close box or File's
 * Close. When the program ends, the status line shows its exit code. */
static void run(KitWindow *kw, TermView *view, int32_t child)
{
    KTaskInfo info;

    for (;;) {
        term_view_poll(view);
        term_paste_feed(view);
        if (!view->done && !live_child(child, &info)) {
            term_view_done(view, exit_code(child));
        }
        if (kit_window_step(kw) != 0 || view->closing) {
            return;
        }
        TaskSleep(TERM_TURN_MS);
    }
}

int main(int argc, char **argv)
{
    TermStart start;
    char name[TERM_TITLE_MAX + 1];
    KitWindow *kw;
    TermView *view;
    int32_t child;

    parse(argc, argv, &start);
    title(start.program, name);
    kit_register(&term_view_class);
    kw = kit_window_open(name, 80 * KIT_GLYPH_W + TERM_BAR + 2 * TERM_MARGIN, 30 * KIT_GLYPH_H + 2 * TERM_MARGIN,
                         KIT_GLYPH_W + TERM_BAR + 2 * TERM_MARGIN, KIT_GLYPH_H + 2 * TERM_MARGIN);
    view = (TermView *)kit_create(TERM_VIEW_CLASS, 0, 0, 0);
    if (!kw || !view || !view->bar || !view->status) {
        Print("TERM: cannot open a window\n");
        kit_destroy((KitObject *)view);
        kit_window_close(kw);
        return 1;
    }
    view->smooth = !start.classic;
    kit_window_root(kw, (KitObject *)view);
    /* A tile's body reaches the window as a resize the desktop posts while it answers the open
     * (system/gui/surface.HC SurfaceTile), so one step places the view at it, and the console and
     * its program start at the size they are shown at. On DESKTOP no resize comes. */
    child = kit_window_step(kw) == 0 ? start_program(kw, view, &start) : KERR_NOT_FOUND;
    if (child < 0) {
        Print("TERM: cannot run %s: %d\n", start.program, child);
        kit_window_close(kw);
        return 1;
    }
    term_menu_send(kw, view->smooth);
    run(kw, view, child);
    end_tree(child);
    ConFree(view->console);
    kit_window_close(kw);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
