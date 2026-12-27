/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The requests of desktop.v1 that name an object by the path of its file (desktop_protocol.h), as
// /BIN/PROPS sends them: such a path also finds an object that is broken, whose ID may be empty or
// taken twice. A path only selects an object the desktop has scanned. Change writes no field but the
// name and the icon, and the caller's stamp must be that of the object it read.

static I32 EntryFind(U8 *path)
{
    U8 own[GUI_PATH_MAX];

    for (I32 i = 0; i < object_count; i++) {
        if (ObjectPath(own, objects[i].parent, objects[i].file) && !strcmp(own, path)) {
            return i;
        }
    }
    return -1;
}

// Scans the desktop again and shows the page that has the object at path. Returns its slot, or -1.
static I32 EntryRescan(class GuiState *g, U8 *path)
{
    ObjectRefresh(g);
    I32 slot = EntryFind(path);
    if (slot >= 0) {
        ObjectView(g, objects[slot].parent, slot);
    }
    return slot;
}

// Whether text can stand in a descriptor's field of cap bytes with its end (ObjectField).
static Bool EntryField(U8 *text, I32 cap)
{
    I32 i = 0;

    while (i < cap && text[i] >= 32 && text[i] <= 126) {
        i++;
    }
    return i > 0 && i < cap && !text[i];
}

// Writes the object's file again with the request's name and icon. FileWrite gives the new contents
// their own room before it lets go of the old, so a disk with none leaves the object as it was.
static I32 EntryChange(class GuiState *g, I32 slot, DesktopEntry *e)
{
    class DeskObject *o = &objects[slot];
    U8 data[OBJECT_BYTES];

    if (!o->descriptor || o->error || !EntryField(e->name, sizeof(e->name)) || !EntryField(e->icon, sizeof(e->icon))) {
        return KERR_INVALID;
    }
    strcpy(data, "ID=");
    strcat(data, o->id);
    strcat(data, "\nCLASS=");
    strcat(data, o->kind);
    strcat(data, "\nNAME=");
    strcat(data, e->name);
    strcat(data, "\nICON=");
    strcat(data, e->icon);
    strcat(data, "\nTARGET=");
    strcat(data, o->target);
    strcat(data, "\n");
    I32 status = FileWrite(e->path, data, strlen(data));
    if (status < 0) {
        return status;
    }
    slot = EntryRescan(g, e->path);
    return slot < 0 ? KERR_IO : slot;
}

// The slot of the object to answer with, or a negative KERR.
static I32 EntryAction(class GuiState *g, U32 action, DesktopEntry *e)
{
    I32 slot = EntryFind(e->path);

    if (action == DESKTOP_READ) {
        return slot < 0 ? KERR_NOT_FOUND : slot;
    }
    if (!ON_DESK(g) || g->lent || g->asking || swallow || capture_port) {
        return KERR_BUSY;
    }
    if (slot < 0) {
        return KERR_NOT_FOUND;
    }
    if (objects[slot].stamp != e->stamp) {
        return KERR_EXISTS;
    }
    if (!FolderUnchanged(slot)) {
        // Another program wrote or removed the file: the caller reads what is there now.
        return EntryRescan(g, e->path) < 0 ? KERR_NOT_FOUND : KERR_EXISTS;
    }
    if (action == DESKTOP_CHANGE) {
        return EntryChange(g, slot, e);
    }
    if (objects[slot].error) {
        return KERR_INVALID;
    }
    ObjectOpen(g, slot);
    return slot;
}

static U0 EntryFill(DesktopEntry *e, class DeskObject *o)
{
    memset(e, 0, sizeof(*e));
    ObjectPath(e->path, o->parent, o->file);
    e->stamp = o->stamp;
    e->editable = o->descriptor && !o->error;
    strcpy(e->name, o->label);
    strcpy(e->icon, o->icon);
    strcpy(e->id, o->id);
    strcpy(e->kind, o->kind);
    strcpy(e->target, o->target);
    if (o->error) {
        strcpy(e->error, o->error);
    } else if (!strcmp(o->kind, "shadow")) {
        strcpy(e->points, objects[o->resolved].label);
        strcpy(e->target, objects[o->resolved].target);
    }
}

// Answers in the caller's block, which holds a DesktopEntry.
static I32 EntryRequest(class GuiState *g, U32 action, DesktopEntry *shared)
{
    DesktopEntry e;
    I32 slot = KERR_INVALID;

    memcpy(&e, shared, sizeof(e));
    if (!e.path[sizeof(e.path) - 1]) {
        slot = EntryAction(g, action, &e);
    }
    if (slot >= 0) {
        // Opening a folder shows it, and leaves the slots as they are.
        EntryFill(&e, &objects[slot]);
        memcpy(shared, &e, sizeof(e));
    }
    return slot < 0 ? slot : 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
