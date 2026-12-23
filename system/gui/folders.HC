/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Folder views reuse the desktop's icon rail. Only the physical directories
// under DESKTOP participate. A folder descriptor such as /BIN still runs LS.
static Bool FolderUpHit(class GuiState *g)
{
    return object_parent >= 0 && g->pointer_y / GUI_CELL_H == 1 &&
           g->pointer_x >= 8 && g->pointer_x < 120;
}

static U0 FolderPress(class GuiState *g)
{
    if (!object_problem && g->pointer_x >= 8 && g->pointer_x < 120 && g->pointer_y / GUI_CELL_H == 44) {
        if (!*g->cmdline) {
            strcpy(g->cmdline, "desktop mkdir ");
        }
        CmdlineFocus(g, true);
    } else if (FolderUpHit(g)) {
        ObjectView(g, objects[object_parent].parent, object_parent);
    } else if (g->pointer_x >= 8 && g->pointer_x < 120 && g->pointer_y / GUI_CELL_H == 43 &&
               object_end - object_first > OBJECT_PAGE) {
        object_start += OBJECT_PAGE;
        if (object_start >= object_end) {
            object_start = object_first;
        }
        DeskDirty(g);
    } else {
        held_object = ObjectHit(g);
    }
}

static Bool FolderUnchanged(I32 slot)
{
    KFileStat stat;
    U8 path[GUI_PATH_MAX];
    if (slot < 0) {
        return FileStat(object_dir, &stat) == 0 && stat.is_dir && desktop_stamp == stat.stamp;
    }
    class DeskObject *o = &objects[slot];
    return ObjectPath(path, o->parent, o->file) && FileStat(path, &stat) == 0 &&
           o->directory == stat.is_dir && o->stamp == stat.stamp;
}

static I32 FolderCreate(class GuiState *g, U8 *name)
{
    U8 path[GUI_PATH_MAX];
    if (!*name || strlen(name) > GUI_NAME_MAX || strchr(name, '/') ||
        !strcmp(name, ".") || !strcmp(name, "..") || !ObjectPath(path, object_parent, name)) {
        CmdlineMessage(g, "Use desktop mkdir NAME with one valid folder name", "");
        return COMMAND_FAILED;
    }
    if (object_problem || object_count >= OBJECT_LIMIT || !FolderUnchanged(object_parent) ||
        DirMake(path)) {
        CmdlineMessage(g, "Cannot create folder ", name);
        return COMMAND_FAILED;
    }
    ObjectRefresh(g);
    U8 id[GUI_PATH_MAX];
    strcpy(id, "@");
    strcat(id, path + strlen(object_dir) + 1);
    I32 slot = ObjectFind(id);
    if (slot >= 0) {
        ObjectView(g, objects[slot].parent, slot);
    }
    CmdlineMessage(g, "Created folder ", name);
    return COMMAND_NO_PANE;
}

// Move descriptors only. Ordinary @path references would silently change
// identity. FileRename refuses an occupied name, even with different case.
static U0 FolderMove(class GuiState *g, I32 slot, I32 dest)
{
    class DeskObject *o = &objects[slot];
    U8 from[GUI_PATH_MAX];
    U8 to[GUI_PATH_MAX];
    if (o->error || o->id[0] == '@') {
        CmdlineMessage(g, "Only valid .OBJ entries can be moved", "");
        return;
    }
    if (!FolderUnchanged(dest) || !FolderUnchanged(slot)) {
        CmdlineMessage(g, "Desktop changed. Refresh with F10 desktop", "");
        return;
    }
    if (!ObjectPath(from, o->parent, o->file) || !ObjectPath(to, dest, o->file) || FileRename(from, to)) {
        CmdlineMessage(g, "Cannot move ", o->file);
        return;
    }
    U8 id[GUI_NAME_MAX + 1];
    strcpy(id, o->id);
    ObjectRefresh(g);
    I32 moved = ObjectFind(id);
    if (moved >= 0) {
        ObjectView(g, objects[moved].parent, moved);
    }
    CmdlineMessage(g, "Moved to ", to);
}

// Share hit testing between the drag prompt and the actual release.
// -1 is the root folder, so an invalid drop has a separate sentinel.
#define NO_FOLDER -2

static I32 FolderDestination(class GuiState *g)
{
    if (DeskHit(g) >= 0) {
        return NO_FOLDER;
    }
    if (FolderUpHit(g)) {
        return objects[object_parent].parent;
    }
    I32 hit = ObjectHit(g);
    return hit >= 0 && objects[hit].directory ? hit : NO_FOLDER;
}

// The object being dragged to a folder, whose hint shows, or NULL.
static class DeskObject *FolderHeld(class GuiState *g)
{
    if (held_object < 0 || g->cmdline_focus) {
        return NULL;
    }
    class DeskObject *o = &objects[held_object];
    return o->error || o->id[0] == '@' ? NULL : o;
}

// The hint as text for the bar (runbox.HC), in out, which holds GUI_CMDLINE_MAX + 1 bytes.
static Bool FolderNote(class GuiState *g, U8 *out)
{
    class DeskObject *o = FolderHeld(g);
    if (!o) {
        return false;
    }
    I32 dest = FolderDestination(g);
    U8 *to = dest < 0 ? (U8 *)"DESKTOP" : objects[dest].label;
    strcpy(out, o->label);
    strcat(out, dest == NO_FOLDER ? "   Drag onto a folder or [Up] to move" : "   Release to move into   ");
    if (dest != NO_FOLDER) {
        I32 length = strlen(out);
        strncpy(out + length, to, GUI_CMDLINE_MAX - length);
        out[GUI_CMDLINE_MAX] = 0;
    }
    return true;
}

static Bool FolderHint(class GuiState *g)
{
    class DeskObject *o = FolderHeld(g);
    if (!o) {
        return false;
    }
    class Theme *t = &g->theme;
    I32 dest = FolderDestination(g);
    I32 x = RowText(1, o->label, t->icon_back, t->icon, false);
    if (dest == NO_FOLDER) {
        RowText(x, "   Drag onto a folder or [Up] to move", t->bar_text, t->cmdline, false);
    } else {
        x = RowText(x, "   Release to move into   ", t->bar_text, t->cmdline, false);
        RowText(x, dest < 0 ? (U8 *)"DESKTOP" : objects[dest].label, t->icon_back, t->icon, false);
    }
    return true;
}

// Carry a compact label beside the pointer. Invert it over a valid
// destination. The command line gives the full name and intended action.
static U0 ObjectTag(class GuiState *g)
{
    if (held_object < 0 || visible || failure || ObjectHit(g) == held_object) {
        return;
    }
    class DeskObject *o = &objects[held_object];
    if (o->error || o->id[0] == '@') {
        return;
    }
    class Theme *t = &g->theme;
    I32 dest = FolderDestination(g);
    U32 fg = dest == NO_FOLDER ? t->icon : t->icon_back;
    U32 bg = dest == NO_FOLDER ? t->icon_back : t->icon;
    I32 w = DeskClamp(strlen(o->label) + 3, 4, 22);
    I32 x = DeskClamp(g->pointer_x / 8 + 2, 0, GUI_COLUMNS - w);
    I32 y = DeskClamp(g->pointer_y / 16 + 1, 1, DESK_BOTTOM / GUI_CELL_H - 1);
    shown.x = x;
    shown.y = y;
    shown.w = w;
    shown.h = 1;
    __builtin_movew(EdgeRow(0), (U32 *)ScreenMap() + y * GUI_COLUMNS + x, w);
    RowClear(fg, bg);
    RowText(0, dest == NO_FOLDER ? "- " : "> ", fg, bg, false);
    RowText(2, o->label, fg, bg, t->upper);
    ScreenCells(x, y, chrome_row, w);
    visible = true;
}

// A click opens an object. Further clicks within OPEN_REPEAT_MS of the last, the rest of a double
// or triple click, open nothing, whichever object they land on: a folder that opened may have put
// another object under the pointer. Each such click restarts the wait.
#define OPEN_REPEAT_MS 500
static U32 opened_at;
static Bool opened_once;

static U0 FolderRelease(class GuiState *g)
{
    I32 dest = FolderDestination(g);
    if (dest != NO_FOLDER && dest != held_object) {
        FolderMove(g, held_object, dest);
    } else if (DeskHit(g) < 0 && ObjectHit(g) == held_object) {
        U32 now = TimeMs();
        if (!opened_once || now - opened_at >= OPEN_REPEAT_MS) {
            ObjectOpen(g, held_object);
        }
        opened_at = now;
        opened_once = true;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
