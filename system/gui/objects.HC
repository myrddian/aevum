/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The directory is authoritative. Rebuild the cache on entry and explicit
// refresh, never in the drawing loop. The inspector retains a slot only
// while the cache is unchanged.
#define OBJECT_LIMIT 32
#define OBJECT_PAGE 8
#define OBJECT_BYTES 320
#define OBJECT_LISP "/BIN/LISP"

class DeskObject {
    U8 file[GUI_NAME_MAX + 1];
    U8 id[GUI_NAME_MAX + 2];
    U8 kind[16];
    U8 label[GUI_NAME_MAX + 1];
    U8 icon[16];
    U8 target[GUI_PATH_MAX];
    U8 *error;
    I32 link;     // direct edge for a shadow, or a lookup failure
    I32 resolved; // terminal object after following the chain
};

static class DeskObject objects[OBJECT_LIMIT];
static I32 object_count, object_start;
static I32 inspected = -1;
static U8 object_dir[GUI_PATH_MAX];
static U8 *object_problem;

static Bool ObjectEqual(U8 *a, U8 *b)
{
    return strlen(a) == strlen(b) && CompleteSame(a, b, strlen(a));
}

static U0 ObjectPath(U8 *path, U8 *file)
{
    strcpy(path, object_dir);
    strcat(path, "/");
    strcat(path, file);
}

static Bool ObjectWrite(U8 *file, U8 *data)
{
    KFileStat stat;
    U8 path[GUI_PATH_MAX];
    ObjectPath(path, file);
    return FileStat(path, &stat) == KERR_NOT_FOUND && FileWrite(path, data, strlen(data)) == 0;
}

static U0 ObjectSeed()
{
    // Only a newly created directory gets defaults. An empty desktop is valid.
    U8 *files[6] = {"SHELL.OBJ", "FILES.OBJ", "PIXEL.OBJ", "MUSIC.OBJ", "CREATE.OBJ", "LISTEN.OBJ"};
    U8 *data[6] = {
        "ID=shell\nCLASS=console\nNAME=Shell\nICON=shell\nTARGET=/BIN/SHELL\n",
        "ID=files\nCLASS=folder\nNAME=Files\nICON=files\nTARGET=/BIN\n",
        "ID=pixel\nCLASS=program\nNAME=Pixel\nICON=paint\nTARGET=/BIN/PIXEL\n",
        "ID=music\nCLASS=program\nNAME=Music\nICON=music\nTARGET=/BIN/MUSIC\n",
        "ID=create\nCLASS=program\nNAME=Create\nICON=settings\nTARGET=/BIN/CREATE\n",
        "ID=listener\nCLASS=listener\nNAME=Listener\nICON=lisp\nTARGET=/BIN/LISP\n"
    };
    for (I32 i = 0; i < 6; i++) {
        if (!ObjectWrite(files[i], data[i])) {
            object_problem = "Cannot seed desktop";
            return;
        }
    }
}

// Fixed order, no evaluation, unknown fields or silent truncation.
static Bool ObjectField(U8 **cursor, U8 *key, U8 *out, I32 cap)
{
    U8 *s = *cursor;
    if (strncmp(s, key, strlen(key))) {
        return false;
    }
    s += strlen(key);
    U8 *end = strchr(s, '\n');
    I32 n = end ? end - s : strlen(s);
    *cursor = end ? end + 1 : s + n;
    if (n && s[n - 1] == '\r') {
        n--;
    }
    if (!n || n >= cap) {
        return false;
    }
    for (I32 i = 0; i < n; i++) {
        if (s[i] < 32 || s[i] > 126) {
            return false;
        }
    }
    memcpy(out, s, n);
    out[n] = 0;
    return true;
}

static Bool ObjectParse(class DeskObject *o, U8 *path)
{
    U8 data[OBJECT_BYTES + 1];
    U8 *s = data;
    I32 size = FileRead(path, data, OBJECT_BYTES);
    if (size <= 0 || size > OBJECT_BYTES || memchr(data, 0, size)) {
        return false;
    }
    data[size] = 0;
    if (!ObjectField(&s, "ID=", o->id, GUI_NAME_MAX + 1) ||
        !ObjectField(&s, "CLASS=", o->kind, sizeof(o->kind)) ||
        !ObjectField(&s, "NAME=", o->label, sizeof(o->label)) ||
        !ObjectField(&s, "ICON=", o->icon, sizeof(o->icon)) ||
        !ObjectField(&s, "TARGET=", o->target, sizeof(o->target)) || *s ||
        o->id[0] == '@' || strchr(o->id, ' ') || strchr(o->id, '/')) {
        return false;
    }
    if (!strcmp(o->kind, "shadow")) {
        return true;
    }
    if (!strcmp(o->kind, "listener")) {
        return !strcmp(o->target, OBJECT_LISP);
    }
    return o->target[0] == '/' && (!strcmp(o->kind, "program") || !strcmp(o->kind, "console") ||
           !strcmp(o->kind, "folder") || !strcmp(o->kind, "document"));
}

static U0 ObjectRead(class DeskObject *o, U8 *file)
{
    U8 path[GUI_PATH_MAX];
    U8 *ext = strrchr(file, '.');
    I32 n = strlen(file);
    Bool folder = file[n - 1] == '/';
    if (folder) {
        file[n - 1] = 0;
    }
    ObjectPath(path, file);
    strcpy(o->file, file);
    if (!folder && ext && ObjectEqual(ext, ".OBJ")) {
        if (ObjectParse(o, path)) {
            return;
        }
        o->error = "Malformed object";
        strcpy(o->kind, "invalid");
        o->id[0] = 0;
    } else {
        strcpy(o->kind, folder ? "folder" : "document");
        strcpy(o->id, "@");
        strcat(o->id, file);
    }
    strcpy(o->icon, "files");
    strcpy(o->label, file);
    strcpy(o->target, path);
}

// A duplicate invalidates every claimant, even the first. Never select a
// different target just because directory order changed.
static I32 ObjectFind(U8 *id)
{
    I32 found = -1;
    for (I32 i = 0; i < object_count; i++) {
        if (ObjectEqual(objects[i].id, id)) {
            if (found >= 0) {
                return -2;
            }
            found = i;
        }
    }
    return found;
}

static U0 ObjectResolve(class DeskObject *o)
{
    I32 slot = o - objects;
    for (I32 depth = 0; depth <= object_count; depth++) {
        if (slot < 0) {
            o->error = slot == -2 ? "Duplicate ID" : "Missing target";
            return;
        }
        class DeskObject *p = &objects[slot];
        if (strcmp(p->kind, "shadow")) {
            o->resolved = slot;
            return;
        }
        slot = p->link;
    }
    o->error = "Shadow cycle";
}

static U0 ObjectRefresh(class GuiState *g)
{
    inspected = -1;
    object_count = 0;
    object_start = 0;
    object_problem = NULL;
    DeskDirty(g);
    strcpy(object_dir, g->home);
    strcat(object_dir, "/DESKTOP");
    if (DirMake(object_dir) == 0) {
        ObjectSeed();
    }
    // Reuse the command completer's scratch buffer between commands.
    I32 count = DirList(object_dir, complete_list, COMPLETE_LIST_MAX);
    if (count < 0 || count > OBJECT_LIMIT) {
        object_problem = count == KERR_NO_SPACE || count > OBJECT_LIMIT ? "Over 32 entries" : "Cannot read folder";
        return;
    }
    memset(objects, 0, sizeof(objects));
    U8 *s = complete_list;
    while (object_count < count) {
        U8 *end = strchr(s, '\n');
        *end = 0;
        ObjectRead(&objects[object_count++], s);
        s = end + 1;
    }
    // Look up each edge once. Walking a chain then only follows indices.
    for (I32 i = 0; i < object_count; i++) {
        class DeskObject *o = &objects[i];
        if (!o->error && ObjectFind(o->id) == -2) {
            o->error = "Duplicate ID";
        } else if (!strcmp(o->kind, "shadow")) {
            o->link = ObjectFind(o->target);
        }
    }
    for (I32 i = 0; i < object_count; i++) {
        if (!objects[i].error) {
            ObjectResolve(&objects[i]);
        }
    }
}

static I32 ObjectInspect(class GuiState *g, U8 *id)
{
    I32 slot = ObjectFind(id);
    if (slot < 0) {
        CmdlineMessage(g, slot == -2 ? "Duplicate ID " : "No desktop object ", id);
        return COMMAND_FAILED;
    }
    object_start = slot / OBJECT_PAGE * OBJECT_PAGE;
    inspected = slot;
    DeskDirty(g);
    return COMMAND_NO_PANE;
}

static I32 ObjectVisible()
{
    return DeskClamp(object_count - object_start, 0, OBJECT_PAGE);
}

static I32 ObjectHit(class GuiState *g)
{
    I32 y = g->pointer_y - 48;
    if (g->pointer_x < 16 || g->pointer_x >= 104 || y < 0 || y / 80 >= ObjectVisible() || y % 80 >= 64) {
        return -1;
    }
    return object_start + y / 80;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
