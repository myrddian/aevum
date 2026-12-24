// Copyright (c) 2026 Enzo Reyes.
// Licensed under the GNU General Public License, version 3 or any later version.
// Distributed without warranty, including implied warranties of merchantability or fitness for a
// particular purpose. See LICENSE for the terms governing use, modification, and redistribution.

// The file explorer, /BIN/FILES (system/files), and what it asks of the desktop. The desktop keeps one
// for itself (single_window.HC): a folder opened while it is there makes it go to that folder. It asks
// where to go when it starts, once a second and when it gets DESKTOP_FILES_GO, as its own menus have no
// use for a path. In turn the desktop opens a file for it, by the class the object server has for its
// suffix, in the editor or as a program. The path names a file on the disk and is passed on as one
// argument. No client's text is run as a command line.

#define FILES_EDITOR "/BIN/EMACS"

static U8 files_where[GUI_PATH_MAX] = "/"; // the folder last asked for
static U32 files_asked = 1;                // changes each time one is

// Shows folder in the file explorer, starting it when there is none. Returns as SingleOpen does.
static I32 FilesOpen(class GuiState *g, U8 *folder)
{
    strcpy(files_where, folder);
    files_asked++;
    I32 slot = SingleOpen(g, GUI_FILES, "");
    if (slot >= 0) {
        PostOrdered(&g->panes[slot], GUI_EVENT_MENU | DESKTOP_FILES_GO);
    }
    return slot;
}

// The class whose FILES= lists the suffix of path, or NULL.
static ObjClassInfo *FilesClass(U8 *path)
{
    U8 *dot = strrchr(path, '.');
    I32 length = dot && !strchr(dot, '/') ? strlen(dot) : 0;

    for (U32 i = 0; i < registry.count && length; i++) {
        ObjClassInfo *c = &registry.classes[i];
        U8 *s = c->files;
        while (*s) {
            U8 *end = strchr(s, ',');
            I32 n = end ? end - s : strlen(s);
            if (n == length && CompleteSame(dot, s, n)) {
                return c->server == OBJ_SERVER_PROGRAM && c->code[0] ? c : NULL;
            }
            s += end ? n + 1 : n;
        }
    }
    return NULL;
}

// Opens path in program, which has a window of its own or takes one of TERM's.
static I32 FilesProgram(class GuiState *g, U8 *program, U8 *path, Bool window)
{
    I32 result;
    U8 *none = "";

    if (stack_size >= DESK_LIMIT || PaneSlot(g) < 0) {
        CmdlineMessage(g, "Close a window first", "");
        return KERR_NO_SPACE;
    }
    if (window) {
        result = TaskRunArgs(program, path, strlen(path) + 1, TASK_INTERACTIVE, 0, 0);
        if (result > 0) {
            StartAdd(result, program, true);
        }
        return result < 0 ? result : 0;
    }
    // Packed argv keeps a file name containing spaces in one argument.
    g->opening.arg_bytes = path ? strlen(path) + 1 : 0;
    result = CommandOpen(g, program, path ? path : none);
    g->opening.arg_bytes = 0;
    return result < 0 && result != COMMAND_NO_PANE ? KERR_NOT_PROGRAM : 0;
}

// An object on the desktop opens as its icon does, or shows its Properties.
static I32 FilesObject(class GuiState *g, U8 *path, Bool properties)
{
    I32 slot = EntryFind(path);

    if (slot < 0) {
        return KERR_NOT_FOUND;
    }
    if (properties) {
        return PropsOpen(g, slot) == COMMAND_FAILED ? KERR_NO_SPACE : 0;
    }
    ObjectOpen(g, slot);
    return 0;
}

static I32 FilesLaunch(class GuiState *g, DesktopFile *f)
{
    KFileStat stat;

    if (!ON_DESK(g) || g->lent || g->asking || swallow || capture_port) {
        return KERR_BUSY;
    }
    if (f->path[0] != '/' || strlen(f->path) >= GUI_PATH_MAX) {
        return KERR_INVALID;
    }
    I32 status = FileStat(f->path, &stat);
    if (status || stat.is_dir) {
        return status ? status : KERR_INVALID;
    }
    if (f->how == DESKTOP_AS_OBJECT || f->how == DESKTOP_AS_PROPERTIES) {
        return FilesObject(g, f->path, f->how == DESKTOP_AS_PROPERTIES);
    }
    if (f->how == DESKTOP_AS_PROGRAM) {
        return FilesProgram(g, f->path, NULL, false);
    }
    if (f->how == DESKTOP_AS_CLASS) {
        ObjClassInfo *c = FilesClass(f->path);
        return c ? FilesProgram(g, c->code, f->path, c->run == OBJ_RUN_WINDOW) : KERR_NOT_PROGRAM;
    }
    return f->how == DESKTOP_AS_TEXT ? FilesProgram(g, FILES_EDITOR, f->path, false) : KERR_INVALID;
}

// Answers in the caller's block, which holds a DesktopFile. Only the explorer that the desktop keeps is
// told to go elsewhere: one that a shell started stays where it is.
static I32 FilesRequest(class GuiState *g, U32 action, DesktopFile *shared, I32 sender)
{
    DesktopFile f;

    memcpy(&f, shared, sizeof(f));
    if (action == DESKTOP_LAUNCH) {
        return f.path[sizeof(f.path) - 1] ? KERR_INVALID : FilesLaunch(g, &f);
    }
    memset(&f, 0, sizeof(f));
    strcpy(f.home, g->home);
    strcpy(f.path, "/");
    if (SingleOwns(GUI_FILES, sender)) {
        strcpy(f.path, files_where);
        f.how = files_asked;
    }
    memcpy(shared, &f, sizeof(f));
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
