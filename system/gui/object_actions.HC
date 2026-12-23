/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Resolve only the selected object's default action. No descriptor gets
// passed to the shell or interpreted as a command line.
static I32 ObjectDefault(class GuiState *g, I32 slot)
{
    class DeskObject *o = &objects[slot];
    KFileStat stat;
    Bool folder = !strcmp(o->kind, "folder");
    if (FileStat(o->target, &stat) || folder != stat.is_dir) {
        CmdlineMessage(g, "Unavailable target ", o->target);
        return KERR_NOT_FOUND;
    }
    if (o->directory) {
        ObjectView(g, slot, -1);
        return 0;
    }
    I32 result;
    if (!strcmp(o->kind, "program") && ObjectEqual(o->target, GUI_ABOUT)) {
        // About keeps one window, which it shows even with DESKTOP full (about_open.HC).
        result = AboutOpen(g);
        return result == COMMAND_FAILED ? KERR_NO_SPACE : 0;
    }
    U8 *started = NULL; // the program of an object that opens its own window
    if (stack_size >= DESK_LIMIT || PaneSlot(g) < 0) {
        CmdlineMessage(g, "Close a window first", "");
        return KERR_NO_SPACE;
    }
    if (!strcmp(o->kind, "program") && ObjectEqual(o->target, GUI_LOGO)) {
        // Logo keeps one window: a second open focuses it (launcher.HC).
        result = LaunchLogo(g) == COMMAND_FAILED ? KERR_NO_SPACE : 0;
    } else if (!strcmp(o->kind, "program")) {
        started = o->target;
        result = TaskRunWith(started, NULL, TASK_INTERACTIVE, 0);
    } else if (!strcmp(o->kind, "sprite")) {
        started = "/BIN/PIXEL";
        result = TaskRunArgs(started, o->target, strlen(o->target) + 1, TASK_INTERACTIVE, 0, 0);
    } else if (folder || !strcmp(o->kind, "document")) {
        // Packed argv keeps a file name containing spaces in one argument.
        U8 args[GUI_PATH_MAX + 3];
        I32 offset = folder ? 3 : 0;
        strcpy(args, "-1");
        strcpy(args + offset, o->target);
        g->opening.arg_bytes = offset + strlen(o->target) + 1;
        result = CommandOpen(g, folder ? "/BIN/LS" : "/BIN/EMACS", args);
        g->opening.arg_bytes = 0;
    } else {
        result = CommandOpen(g, o->target, !strcmp(o->kind, "listener") ? "--desktop" : "");
    }
    if (started && result > 0) {
        StartAdd(result, started, true);
    }
    // A TERM window on DESKTOP comes once TERM runs: no pane yet (CommandOpen). In a tiled frame
    // no pane means TERM ended before its tile was kept.
    if (result < 0 && !(result == COMMAND_NO_PANE && ON_DESK(g))) {
        CmdlineMessage(g, "Cannot launch ", o->label);
        return result;
    }
    return 0;
}

// Only interactive opens go through a Listener. Its default method calls
// ObjectDefault over IPC, so forwarding cannot recurse into itself.
static U0 ObjectOpen(class GuiState *g, I32 slot)
{
    class DeskObject *o = &objects[slot];
    if (o->error) {
        inspected = slot;
        InspectDamage();
        return;
    }
    o = &objects[o->resolved];
    U8 port[PORT_NAME_SIZE];
    if (strlen(o->kind) + 5 >= sizeof(port)) {
        ObjectDefault(g, o - objects);
        return;
    }
    strcpy(port, "desk.");
    strcat(port, o->kind);
    I32 listener = PortFind(port);
    if (listener > 0 && o->stamp) {
        KMessage msg;
        msg.type = DESKTOP_EVENT;
        msg.size = sizeof(o->stamp);
        memcpy(msg.data, &o->stamp, msg.size);
        I32 sent = MsgSend(listener, &msg, NULL);
        if (sent == 0 || sent == KERR_BUSY) {
            CmdlineMessage(g, sent ? "Listener busy: " : "Sent to Lisp: ", o->label);
            return;
        }
    }
    ObjectDefault(g, o - objects);
}

// Do not silently reconnect a dangling shadow to an unrelated new link.
static Bool ObjectReferenced(U8 *id)
{
    for (I32 i = 0; i < object_count; i++) {
        if (!strcmp(objects[i].kind, "shadow") && ObjectEqual(objects[i].target, id)) {
            return true;
        }
    }
    return false;
}

static I32 ObjectShadow(class GuiState *g, I32 slot, I32 parent)
{
    class DeskObject *o = &objects[objects[slot].resolved];
    U8 id[16];
    U8 file[24];
    U8 data[OBJECT_BYTES];
    KFileStat stat;
    U8 path[GUI_PATH_MAX];
    if (!FolderUnchanged(parent)) {
        CmdlineMessage(g, "Desktop changed. Refresh with F10 desktop", "");
        return KERR_INVALID;
    }
    if (object_count >= OBJECT_LIMIT) {
        CmdlineMessage(g, "Desktop full", "");
        return KERR_INVALID;
    }
    for (I32 i = 1; i <= 3 * OBJECT_LIMIT; i++) {
        strcpy(id, "LINK");
        AppendDecimal(id, i);
        strcpy(file, id);
        strcat(file, ".OBJ");
        if (!ObjectPath(path, parent, file)) {
            break;
        }
        if (ObjectFind(id) != -1 || ObjectReferenced(id) || FileStat(path, &stat) != KERR_NOT_FOUND) {
            continue;
        }
        strcpy(data, "ID=");
        strcat(data, id);
        strcat(data, "\nCLASS=shadow\nNAME=");
        strcat(data, o->label);
        strcat(data, "\nICON=");
        strcat(data, o->icon);
        strcat(data, "\nTARGET=");
        strcat(data, o->id);
        strcat(data, "\n");
        if (!ObjectWrite(parent, file, data)) {
            break;
        }
        ObjectRefresh(g);
        I32 added = ObjectFind(id);
        if (added >= 0) {
            ObjectView(g, objects[added].parent, added);
            CmdlineMessage(g, "Created shadow ", file);
            return added;
        }
        break;
    }
    CmdlineMessage(g, "Cannot create shadow", "");
    return KERR_IO;
}

// A fresh Listener gets one quoted tuple. Escape the only special bytes
// in Lisp strings. Allow for two fully escaped paths before checking the FIFO budget.
static U0 ObjectString(U8 *form, U8 *s)
{
    U8 *p = form + strlen(form);
    *p++ = ' ';
    *p++ = '"';
    while (*s) {
        if (*s == '"' || *s == '\\') {
            *p++ = '\\';
        }
        *p++ = *s++;
    }
    *p++ = '"';
    *p = 0;
}

static U0 ObjectListen(class GuiState *g, I32 slot)
{
    class DeskObject *o = &objects[slot];
    U8 form[4 * GUI_PATH_MAX + 96];
    U8 path[GUI_PATH_MAX];
    ObjectPath(path, o->parent, o->file);
    strcpy(form, "(defparameter *object* '(");
    ObjectString(form, o->id);
    ObjectString(form, o->kind);
    ObjectString(form, path);
    strcat(form, "))\n*object*\n");
    if (strlen(form) > 256) {
        CmdlineMessage(g, "Object exceeds Listener queue", "");
        return;
    }
    // A Listener in TERM gets the form as TERM's --type text; one in a text pane gets it pushed here.
    term_type = form;
    I32 pane = CommandOpen(g, OBJECT_LISP, "--desktop");
    term_type = NULL;
    if (pane >= 0 && g->panes[pane].kind == PANE_TEXT) {
        for (I32 i = 0; form[i]; i++) {
            if (ConPush(g->panes[pane].console, (ROUTE_CHAR << 24) | form[i])) {
                CmdlineMessage(g, "Listener input failed", "");
                return;
            }
        }
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
