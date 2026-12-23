/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "protocol.h"

/* Text panes a program launches (aevum_gui.h). */

/* Only a client that requests control retains the launch page. Its non-reused
 * handle gives the GUI a lifetime check independent of the launcher's task ID. */
int32_t gui_console_open(GuiConsole *out, const char *path, const char *args)
{
    GuiConsoleLaunch *launch;
    KMessage msg = {0};
    if (!path) {
        path = "/BIN/SHELL";
    }
    if ((out && out->control) || path[0] != '/' || strlen(path) >= sizeof launch->path ||
        (args && strlen(args) >= sizeof launch->args)) {
        return KERR_INVALID;
    }
    int32_t service = PortFind(GUI_SERVICE);
    if (service < 0) {
        return service;
    }
    int32_t handle = ShmCreate(sizeof *launch);
    if (handle < 0) {
        return handle;
    }
    launch = ShmMap(handle, 0, sizeof *launch);
    if (!launch) {
        ShmClose(handle);
        return KERR_NOT_FOUND;
    }
    strcpy(launch->path, path);
    if (args) {
        strcpy(launch->args, args);
    }
    msg.type = GUI_CONSOLE_OPEN;
    msg.size = sizeof handle;
    memcpy(msg.data, &handle, sizeof handle);
    int32_t result = gui_ask(service, &msg);
    if (!result) {
        result = (int32_t)msg.type;
    }
    if (!result && msg.size != sizeof(GuiConsole)) {
        result = KERR_INVALID;
    }
    if (result || !out) {
        ShmClose(handle);
    } else {
        memset(launch, 0, sizeof *launch);
        memcpy(out, msg.data, sizeof *out);
        out->service = service;
        out->control = handle;
    }
    return result;
}

static int32_t console_control(const GuiConsole *pane, uint32_t op)
{
    KMessage msg = {0};
    if (!pane || !pane->control || pane->service <= 0) {
        return KERR_INVALID;
    }
    msg.type = op;
    msg.size = sizeof pane->control;
    memcpy(msg.data, &pane->control, msg.size);
    int32_t result = MsgSend(pane->service, &msg, &msg);
    return result ? result : (int32_t)msg.type;
}

int32_t gui_console_focus(const GuiConsole *pane)
{
    return console_control(pane, GUI_CONSOLE_FOCUS);
}

int32_t gui_console_detach(GuiConsole *pane)
{
    if (!pane || pane->control <= 0) {
        return KERR_INVALID;
    }
    int32_t result = ShmClose(pane->control);
    if (!result) {
        memset(pane, 0, sizeof *pane);
    }
    return result;
}

int32_t gui_console_close(GuiConsole *pane)
{
    int32_t result = console_control(pane, GUI_CONSOLE_CLOSE);
    if (!result || result == KERR_NOT_FOUND) {
        gui_console_detach(pane);
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
