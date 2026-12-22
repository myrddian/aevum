/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The About window: /BIN/ABOUT, a LIBKIT program (system/about) that the System corner's About item
// and the command `about` start. Only one is wanted: while its window is open, minimised or not, both
// raise and focus that window, showing DESKTOP first, and while one is starting they do nothing. It is
// known by the task the GUI started, so no other program named ABOUT is taken for it; one that a shell
// started is a window of its own. The
// path is the GUI's own constant, so no client chooses what runs. The window opens on DESKTOP as every
// GUI_OPEN_KIT window does, so `about` in a tiled frame shows DESKTOP and F9 goes back (surface.HC).

#define ABOUT_NAME "ABOUT"

static I32 about_task;    // the ABOUT the GUI started, until it ends, or 0
static Bool about_opened; // and whether its window has come

// Whether the ABOUT the GUI started is still running. The name guards against its id used again.
static Bool AboutLive()
{
    KTaskInfo info;

    return about_task && TaskInfo(about_task, &info) == 0 && info.state != TASK_FREE &&
           strncmp(info.name, ABOUT_NAME, TASK_NAME_SIZE) == 0;
}

// The pane of the open About window, or -1.
static I32 AboutWindow(class GuiState *g)
{
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED && g->frames[p->frame].desktop && p->task == about_task &&
            AboutLive() && ClientPort(p->task) == p->events) {
            return i;
        }
    }
    return -1;
}

// Shows the About window, starting its program when none is open. Returns the window's pane,
// COMMAND_NO_PANE while its window is still to come, or COMMAND_FAILED after a message.
static I32 AboutOpen(class GuiState *g)
{
    I32 slot = AboutWindow(g);

    if (slot >= 0) {
        if (!ON_DESK(g)) {
            DeskToggle(g);
        }
        FocusSet(g, slot);
        return slot;
    }
    if (!about_opened && AboutLive()) {
        return COMMAND_NO_PANE;
    }
    if (PaneSlot(g) < 0 || stack_size >= DESK_LIMIT) {
        CmdlineMessage(g, "Close a window first", "");
        return COMMAND_FAILED;
    }
    about_opened = false;
    about_task = TaskRun(GUI_ABOUT, TASK_INTERACTIVE);
    if (about_task < 0) {
        "GUI about error %d\n", about_task;
        about_task = 0;
        CmdlineMessage(g, "could not start: ", GUI_ABOUT);
        return COMMAND_FAILED;
    }
    return COMMAND_NO_PANE;
}

// Each turn while the GUI's ABOUT runs: notes that its window has come, and forgets the task when it
// ends. The user is told when it ended without a window.
static U0 AboutCheck(class GuiState *g)
{
    if (!about_task) {
        return;
    }
    if (!AboutLive()) {
        about_task = 0;
        // Unless the bar already says why, as DeskOpen does for a window it refuses.
        if (!about_opened && !g->cmdline_message[0]) {
            CmdlineMessage(g, "could not start: ", GUI_ABOUT);
        }
    } else if (!about_opened) {
        about_opened = AboutWindow(g) >= 0;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
