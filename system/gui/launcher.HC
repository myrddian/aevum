/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// Logo opens its own LIBGUI window. Leave MAIN available for typing and keep
// servicing requests while the new client starts, including its gui_open.
static I32 logo_starting;

static Bool LogoClient(I32 task)
{
    KTaskInfo info;

    return task > 0 && TaskInfo(task, &info) == 0 && strcmp(info.name, "LOGO") == 0;
}

static I32 LaunchLogo(class GuiState *g)
{
    class Pane *p;

    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED && LogoClient(p->task) &&
            ClientPort(p->task) == p->events) {
            FrameSwitch(g, g->frames[p->frame].name);
            FocusSet(g, i);
            return i;
        }
    }
    // Two clicks can arrive in the same event drain, before the first open request.
    if (LogoClient(logo_starting)) {
        return COMMAND_NO_PANE;
    }
    if (service_port < 0 || PaneSlot(g) < 0) {
        CmdlineMessage(g, "Logo needs a free desktop pane.", "");
        return COMMAND_FAILED;
    }
    logo_starting = TaskRun(GUI_LOGO, TASK_INTERACTIVE);
    if (logo_starting < 0) {
        CmdlineMessage(g, "Could not start Logo.", "");
        return COMMAND_FAILED;
    }
    StartAdd(logo_starting, GUI_LOGO, false);
    CmdlineFocus(g, false);
    CmdlineMessage(g, "Opening Logo...", "");
    return COMMAND_NO_PANE;
}

static U0 LogoCheck(class GuiState *g)
{
    if (logo_starting <= 0) {
        return;
    }
    Bool opened = false;
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED && p->task == logo_starting) {
            opened = true;
            break;
        }
    }
    if (!opened && LogoClient(logo_starting)) {
        return;
    }
    logo_starting = 0;
    if (strcmp(g->cmdline_message, "Opening Logo...") == 0) {
        CmdlineMessage(g, "", ""); // with no window, StartCheck says why
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
