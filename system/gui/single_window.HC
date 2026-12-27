/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Windows the desktop keeps one of: the About window, /BIN/ABOUT (system/about), and a Properties window
// for each desktop object, /BIN/PROPS (system/props) with the path of the object's file. Asked for again
// while its window is open, minimised or not, that window is raised and focused, showing DESKTOP first,
// and while its program is starting nothing happens. A window is known by the task the GUI started, so
// no other program of the same name is taken for it; one that a shell started is a window of its own.
// The programs' paths are the GUI's own constants, so no client chooses what runs. Such a window opens on
// DESKTOP as every GUI_OPEN_KIT window does, so `about` in a tiled frame shows DESKTOP and F9 goes back
// (surface.HC).

#define SINGLE_MAX (DESK_LIMIT + 1)

class Single {
    I32 task;    // the program the GUI started, until it ends, or 0
    Bool opened; // and whether its window has come
    U8 *path;
    U8 entry[GUI_PATH_MAX]; // the object's file, empty for About
};

static class Single singles[SINGLE_MAX];

// Whether the program of s is still running. The name guards against its id used again.
static Bool SingleLive(class Single *s)
{
    KTaskInfo info;

    return s->task && TaskInfo(s->task, &info) == 0 && info.state != TASK_FREE &&
           strncmp(info.name, strrchr(s->path, '/') + 1, TASK_NAME_SIZE) == 0;
}

// The pane of the open window of s, or -1.
static I32 SingleWindow(class GuiState *g, class Single *s)
{
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED && g->frames[p->frame].desktop && p->task == s->task &&
            SingleLive(s) && ClientPort(p->task) == p->events) {
            return i;
        }
    }
    return -1;
}

// Starts path, with entry as its one argument when it is not empty.
static I32 SingleStart(class GuiState *g, U8 *path, U8 *entry)
{
    class Single *s = NULL;

    for (I32 i = 0; i < SINGLE_MAX && !s; i++) {
        s = singles[i].task ? NULL : &singles[i];
    }
    if (!s || PaneSlot(g) < 0 || stack_size >= DESK_LIMIT) {
        CmdlineMessage(g, "Close a window first", "");
        return COMMAND_FAILED;
    }
    I32 bytes = *entry ? strlen(entry) + 1 : 0;
    I32 task = TaskRunArgs(path, bytes ? entry : NULL, bytes, TASK_INTERACTIVE, 0, 0);
    if (task < 0) {
        "GUI start error %d\n", task;
        CmdlineMessage(g, "could not start: ", path);
        return COMMAND_FAILED;
    }
    s->task = task;
    s->opened = false;
    s->path = path;
    strcpy(s->entry, entry);
    StartAdd(task, path, false);
    return COMMAND_NO_PANE;
}

// Shows the window of path for entry, starting its program when none is open. Returns the window's
// pane, COMMAND_NO_PANE while its window is still to come, or COMMAND_FAILED after a message.
static I32 SingleOpen(class GuiState *g, U8 *path, U8 *entry)
{
    for (I32 i = 0; i < SINGLE_MAX; i++) {
        class Single *s = &singles[i];
        if (!SingleLive(s) || strcmp(s->path, path) || strcmp(s->entry, entry)) {
            continue;
        }
        I32 slot = SingleWindow(g, s);
        if (slot >= 0) {
            if (!ON_DESK(g)) {
                DeskToggle(g);
            }
            FocusSet(g, slot);
            return slot;
        }
        if (!s->opened) {
            return COMMAND_NO_PANE;
        }
    }
    return SingleStart(g, path, entry);
}

// Whether task is the program of path that the desktop started.
static Bool SingleOwns(U8 *path, I32 task)
{
    for (I32 i = 0; i < SINGLE_MAX; i++) {
        if (singles[i].task == task && SingleLive(&singles[i]) && !strcmp(singles[i].path, path)) {
            return true;
        }
    }
    return false;
}

static I32 AboutOpen(class GuiState *g)
{
    return SingleOpen(g, GUI_ABOUT, "");
}

static I32 PropsOpen(class GuiState *g, I32 slot)
{
    U8 entry[GUI_PATH_MAX];

    if (!ObjectPath(entry, objects[slot].parent, objects[slot].file)) {
        return COMMAND_FAILED;
    }
    return SingleOpen(g, GUI_PROPS, entry);
}

// Each turn: notes whose window has come, and forgets each program that has ended. The user is told
// when one ended without a window (starts.HC).
static U0 SingleCheck(class GuiState *g)
{
    for (I32 i = 0; i < SINGLE_MAX; i++) {
        class Single *s = &singles[i];
        if (s->task && !SingleLive(s)) {
            s->task = 0;
        } else if (s->task && !s->opened) {
            s->opened = SingleWindow(g, s) >= 0;
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
