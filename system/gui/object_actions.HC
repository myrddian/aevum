/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Resolve only the selected object's default action. No descriptor gets
// passed to the shell or interpreted as a command line.
static U0 ObjectOpen(class GuiState *g, I32 slot)
{
    class DeskObject *o = &objects[slot];
    if (o->error) {
        inspected = slot;
        DeskDirty(g);
        return;
    }
    o = &objects[o->resolved];
    KFileStat stat;
    Bool folder = !strcmp(o->kind, "folder");
    if (stack_size >= DESK_LIMIT || PaneSlot(g) < 0) {
        CmdlineMessage(g, "Close a window first", "");
    } else if (FileStat(o->target, &stat) || folder != stat.is_dir) {
        CmdlineMessage(g, "Unavailable target ", o->target);
    } else if (!strcmp(o->kind, "program")) {
        if (TaskRunWith(o->target, NULL, TASK_INTERACTIVE, 0) < 0) {
            CmdlineMessage(g, "Cannot launch ", o->label);
        }
    } else if (folder || !strcmp(o->kind, "document")) {
        // Packed argv keeps a file name containing spaces in one argument.
        U8 args[GUI_PATH_MAX + 3];
        I32 offset = folder ? 3 : 0;
        strcpy(args, "-1");
        strcpy(args + offset, o->target);
        g->opening.arg_bytes = offset + strlen(o->target) + 1;
        CommandOpen(g, folder ? "/BIN/LS" : "/BIN/EMACS", args);
        g->opening.arg_bytes = 0;
    } else {
        CommandOpen(g, o->target, "");
    }
}

static U0 ObjectShadow(class GuiState *g, I32 slot)
{
    class DeskObject *o = &objects[objects[slot].resolved];
    U8 id[16];
    U8 file[24];
    U8 data[OBJECT_BYTES];
    KFileStat stat;
    U8 path[GUI_PATH_MAX];
    if (object_count >= OBJECT_LIMIT) {
        CmdlineMessage(g, "Desktop full", "");
        return;
    }
    for (I32 i = 1; i <= 2 * OBJECT_LIMIT; i++) {
        strcpy(id, "LINK");
        AppendDecimal(id, i);
        strcpy(file, id);
        strcat(file, ".OBJ");
        ObjectPath(path, file);
        if (ObjectFind(id) != -1 || FileStat(path, &stat) != KERR_NOT_FOUND) {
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
        if (!ObjectWrite(file, data)) {
            break;
        }
        ObjectRefresh(g);
        I32 added = ObjectFind(id);
        if (added >= 0) {
            object_start = added / OBJECT_PAGE * OBJECT_PAGE;
            CmdlineMessage(g, "Created shadow ", file);
            return;
        }
        break;
    }
    CmdlineMessage(g, "Cannot create shadow", "");
}

// A fresh Listener gets one quoted tuple. Escape the only special bytes
// in Lisp strings. The longest tuple before escaping is under 200 bytes.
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
    U8 form[384];
    U8 path[GUI_PATH_MAX];
    ObjectPath(path, o->file);
    strcpy(form, "(defparameter *object* '(");
    ObjectString(form, o->id);
    ObjectString(form, o->kind);
    ObjectString(form, path);
    strcat(form, "))\n*object*\n");
    if (strlen(form) > 256) {
        CmdlineMessage(g, "Object exceeds Listener queue", "");
        return;
    }
    I32 pane = CommandOpen(g, OBJECT_LISP, "");
    if (pane >= 0) {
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
