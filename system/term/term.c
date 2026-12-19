/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>
#include <string.h>

#include "term.h"

/* TERM [--classic] [--size WxH] [--type TEXT] [program [args...]]: opens a LIBKIT window, its body
 * W x H pixels with --size (the desktop gives the size of the text pane TERM replaces) or else 80 x
 * 30 cells, makes a console the size of its body, runs program (/BIN/SHELL by default) on it, with
 * its arguments as they came, and shows it until the window closes, by its close box or File's
 * Close. --type types TEXT to the program once it runs, as a paste is typed (the desktop gives a
 * Listener its form so). When the program ends, the status line reads done and its exit code, and
 * the window stays. --classic starts it in the Classic font instead of Smooth, as View's Classic
 * switches it; View's Smooth switches back. Edit's Copy and Paste are also Ctrl+Shift+C and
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
#define TERM_QUIET_MS 1000 /* with no console change or input for this long ... */
#define TERM_NAP_MS 40     /* ... a turn's sleep doubles up to this (ruling R19) */
#define TERM_END_TURNS 100 /* at most 1 s spent waiting for killed tasks to end */
#define TERM_WIDTH (80 * KIT_GLYPH_W + TERM_BAR + 2 * TERM_MARGIN) /* the body of 80 x 30 cells */
#define TERM_HEIGHT (30 * KIT_GLYPH_H + 2 * TERM_MARGIN)
#define TERM_LEAST_W (KIT_GLYPH_W + TERM_BAR + 2 * TERM_MARGIN) /* one cell */
#define TERM_LEAST_H (KIT_GLYPH_H + 2 * TERM_MARGIN)
#define TERM_MOST_W 1024 /* the largest body (spec/abi/libgui-v1.md) */
#define TERM_MOST_H 688

typedef struct {
    bool classic;
    const char *type; /* --type's text, or null */
    int32_t width, height; /* --size's body, or 0 for 80 x 30 cells */
    const char *program;
    char args[TERM_ARGS_MAX];
    uint32_t args_size; /* the program's arguments packed in args, each with its NUL */
} TermStart;

/* The decimal number at *text, up to a byte that is no digit, which *text is left at; -1 for none
 * or one over 4 digits. */
static int32_t number(const char **text)
{
    int32_t n = 0;
    int32_t digits = 0;

    while (**text >= '0' && **text <= '9' && digits < 5) {
        n = 10 * n + (**text - '0');
        (*text)++;
        digits++;
    }
    return digits && digits < 5 ? n : -1;
}

/* --size's WxH into start's width and height; a malformed size leaves them 0. */
static void size(const char *text, TermStart *start)
{
    int32_t w = number(&text);
    int32_t h = *text == 'x' ? (text++, number(&text)) : -1;

    if (w > 0 && h > 0 && *text == 0) {
        w = (w < TERM_LEAST_W ? TERM_LEAST_W : w > TERM_MOST_W ? TERM_MOST_W : w) & ~3;
        start->width = w < TERM_LEAST_W ? (TERM_LEAST_W + 3) & ~3 : w;
        start->height = h < TERM_LEAST_H ? TERM_LEAST_H : h > TERM_MOST_H ? TERM_MOST_H : h;
    }
}

/* The options, the program and its arguments, packed as TaskRunArgs takes them so that each keeps
 * its spaces. Arguments that do not fit in TERM_ARGS_MAX are left out from the first that does not. */
static void parse(int argc, char **argv, TermStart *start)
{
    int i = 1;

    start->classic = false;
    start->type = 0;
    start->width = 0;
    start->height = 0;
    for (; i < argc; i++) {
        if (strcmp(argv[i], "--classic") == 0) {
            start->classic = true;
        } else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) {
            size(argv[++i], start);
        } else if (strcmp(argv[i], "--type") == 0 && i + 1 < argc) {
            start->type = argv[++i];
        } else {
            break;
        }
    }
    start->program = argc > i ? argv[i++] : TERM_PROGRAM;
    start->args_size = 0;
    for (; i < argc; i++) {
        size_t size = strlen(argv[i]) + 1;
        if (start->args_size + size > TERM_ARGS_MAX) {
            break;
        }
        memcpy(start->args + start->args_size, argv[i], size);
        start->args_size += size;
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
    child = TaskRunArgs(start->program, start->args, start->args_size, TASK_INTERACTIVE, 0, 0);
    ConChildren(0);
    if (child < 0) {
        ConFree(console);
        return child;
    }
    term_view_attach(view, kw, console, cols, rows, history);
    if (start->type) {
        term_type(view, start->type);
    }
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

/* The next turn's sleep: 10 ms while anything happens; after a second with no console change, no
 * event but the timer and no paste to type, doubling to 40 ms, so an idle TERM costs a full-screen
 * program little. Any change or input brings it back to 10 ms at once. */
static int32_t nap(TermView *view, uint32_t *last, int32_t *quiet, int32_t sleep)
{
    uint32_t now = ConChanged(view->console);
    bool busy = now != *last || view->input || view->paste.at < view->paste.size;

    view->input = false;
    *last = now;
    *quiet = busy ? 0 : *quiet + sleep;
    if (busy || *quiet < TERM_QUIET_MS) {
        return TERM_TURN_MS;
    }
    return sleep * 2 > TERM_NAP_MS ? TERM_NAP_MS : sleep * 2;
}

/* After a step that pushed a key or character, lets the program run (it is ready, at TERM's priority)
 * and draws what it echoed in this turn, not the next: a key's echo would otherwise wait a whole
 * turn's sleep. Returns kit_window_step's result, or 0 when nothing was pushed. */
static int32_t echo(KitWindow *kw, TermView *view)
{
    if (!view->pushed) {
        return 0;
    }
    view->pushed = false;
    TaskYield();
    term_view_poll(view);
    return kit_window_step(kw);
}

/* Reads the console and steps the window until the window closes, by its close box or File's
 * Close. When the program ends, the status line shows its exit code. */
static void run(KitWindow *kw, TermView *view, int32_t child)
{
    KTaskInfo info;
    uint32_t last = 0;
    int32_t quiet = 0;
    int32_t sleep = TERM_TURN_MS;

    for (;;) {
        term_view_poll(view);
        term_paste_feed(view);
        if (!view->done && !live_child(child, &info)) {
            term_view_done(view, exit_code(child));
        }
        if (kit_window_step(kw) != 0 || view->closing) {
            return;
        }
        if (echo(kw, view) != 0 || view->closing) {
            return;
        }
        sleep = nap(view, &last, &quiet, sleep);
        TaskSleep(sleep);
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
    kw = kit_window_open(name, start.width ? start.width : TERM_WIDTH, start.height ? start.height : TERM_HEIGHT,
                         TERM_LEAST_W, TERM_LEAST_H);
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
