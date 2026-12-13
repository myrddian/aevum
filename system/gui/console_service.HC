/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Session-owned virtual consoles. The requested program runs with the same routing,
// resizing, task cleanup and retained exit status as a command-line text pane.

// Snapshot before starting the program. A map is one reference per task, so reject
// a handle already held by the GUI for a pixel window before mapping and closing it.
static Bool ConsoleReadLaunch(class GuiState *g, I32 handle, GuiConsoleLaunch *launch)
{
    I32 i;
    GuiConsoleLaunch *source;

    for (i = 0; i < GUI_PANES_MAX; i++) {
        if (g->panes[i].used &&
            (g->panes[i].shared_id == handle || g->panes[i].control == handle)) {
            return false;
        }
    }
    source = ShmMap(handle, 0, sizeof(*launch));
    if (source == NULL) {
        return false;
    }
    memcpy(launch, source, sizeof(*launch));
    ShmClose(handle);
    return launch->path[0] == '/' && !launch->path[sizeof(launch->path) - 1] &&
           !launch->args[sizeof(launch->args) - 1];
}

static I32 ConsoleLaunch(class GuiState *g, KMessage *msg, I32 service)
{
    GuiConsoleLaunch launch;
    GuiConsole reply;
    I32 handle;
    I32 slot;
    class Pane *p;
    U32 size = msg->size;

    msg->size = 0;
    if (size != sizeof(handle)) {
        return KERR_INVALID;
    }
    memcpy(&handle, msg->data, sizeof(handle));
    if (handle == clipboard.handle || !ConsoleReadLaunch(g, handle, &launch)) {
        return KERR_INVALID;
    }
    p = g->focus < 0 ? NULL : &g->panes[g->focus];
    g->opening.kind = PANE_TEXT;
    g->opening.require_task = true;
    g->opening.error = KERR_NO_SPACE;
    slot = PaneSplit(g, p, launch.path, launch.args);
    g->opening.require_task = false;
    if (slot < 0) {
        return g->opening.error;
    }
    p = &g->panes[slot];
    p->launcher = msg->sender;
    p->control = handle;
    FocusSet(g, slot);
    CmdlineFocus(g, false);
    reply.console = p->console;
    reply.task = p->task;
    reply.control = p->control;
    reply.service = service;
    msg->size = sizeof(reply);
    memcpy(msg->data, &reply, sizeof(reply));
    return 0;
}

static I32 ConsoleControl(class GuiState *g, KMessage *msg)
{
    I32 control;
    I32 i;
    class Pane *p;

    if (msg->size != sizeof(control)) {
        return KERR_INVALID;
    }
    memcpy(&control, msg->data, sizeof(control));
    if (control <= 0) {
        return KERR_INVALID;
    }
    for (i = 0; i < GUI_PANES_MAX; i++) {
        p = &g->panes[i];
        if (!p->used || p->control != control) {
            continue;
        }
        if (p->launcher != msg->sender) {
            return KERR_INVALID;
        }
        // A detached launcher or a previous occupant of this task slot no longer
        // holds the launch page. The GUI never keeps it alive between requests.
        if (ShmMap(control, 0, 1) == NULL) {
            return KERR_NOT_FOUND;
        }
        ShmClose(control);
        if (msg->type == GUI_CONSOLE_CLOSE) {
            PaneClose(g, i);
        } else {
            FrameSwitch(g, g->frames[p->frame].name);
            FocusSet(g, i);
        }
        return 0;
    }
    return KERR_NOT_FOUND;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
