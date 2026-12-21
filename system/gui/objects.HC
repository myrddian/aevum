/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The directory is authoritative. Rebuild the cache on entry and explicit
// refresh, never in the drawing loop. The inspector retains a slot only
// while the cache is unchanged.
#define OBJECT_LIMIT 128
#define OBJECT_PAGE 8
#define OBJECT_BYTES 320
#define OBJECT_LISP "/BIN/LISP"

class DeskObject {
    U8 file[GUI_NAME_MAX + 1];
    U8 id[GUI_PATH_MAX]; // @relative/path for ordinary entries
    U8 kind[16];
    U8 label[GUI_NAME_MAX + 1];
    U8 icon[16];
    U8 target[GUI_PATH_MAX];
    U8 *error;
    I32 parent; // directory slot, -1 for DESKTOP
    Bool duplicate;
    Bool directory; // physical directory, never follow a descriptor during scan
    U32 stamp; // revision of the descriptor or physical directory at scan time
    I32 link;     // direct edge for a shadow, or a lookup failure
    I32 resolved; // terminal object after following the chain
};

static class DeskObject objects[OBJECT_LIMIT];
static I32 object_count;
static I32 object_parent, object_first, object_start, object_end;
static I32 inspected = -1;
static U8 object_dir[GUI_PATH_MAX];
static U8 *object_problem;
static U32 desktop_stamp;

static Bool ObjectEqual(U8 *a, U8 *b)
{
    return strlen(a) == strlen(b) && CompleteSame(a, b, strlen(a));
}

static U8 *ObjectDirectory(I32 parent)
{
    return parent < 0 ? object_dir : objects[parent].target;
}

static Bool ObjectPath(U8 *path, I32 parent, U8 *file)
{
    U8 *dir = ObjectDirectory(parent);
    if (strlen(dir) + 1 + strlen(file) >= GUI_PATH_MAX) {
        return false;
    }
    strcpy(path, dir);
    strcat(path, "/");
    strcat(path, file);
    return true;
}

static Bool ObjectWrite(I32 parent, U8 *file, U8 *data)
{
    KFileStat stat;
    U8 path[GUI_PATH_MAX];
    return ObjectPath(path, parent, file) && FileStat(path, &stat) == KERR_NOT_FOUND &&
           FileWrite(path, data, strlen(data)) == 0;
}

static U0 ObjectSeed()
{
    // Only a newly created directory gets defaults. An empty desktop is valid.
    // Logo's object stands in for the Logo button the menu bar's System corner replaced.
    U8 *files[7] = {"SHELL.OBJ", "FILES.OBJ", "PIXEL.OBJ", "MUSIC.OBJ", "CREATE.OBJ", "LISTEN.OBJ",
                    "LOGO.OBJ"};
    U8 *data[7] = {
        "ID=shell\nCLASS=console\nNAME=Shell\nICON=shell\nTARGET=/BIN/SHELL\n",
        "ID=files\nCLASS=folder\nNAME=Files\nICON=files\nTARGET=/BIN\n",
        "ID=pixel\nCLASS=program\nNAME=Pixel\nICON=paint\nTARGET=/BIN/PIXEL\n",
        "ID=music\nCLASS=program\nNAME=Music\nICON=music\nTARGET=/BIN/MUSIC\n",
        "ID=create\nCLASS=program\nNAME=Create\nICON=settings\nTARGET=/BIN/CREATE\n",
        "ID=listener\nCLASS=listener\nNAME=Listener\nICON=lisp\nTARGET=/BIN/LISP\n",
        "ID=logo\nCLASS=program\nNAME=Logo\nICON=logo\nTARGET=/BIN/LOGO\n"
    };
    for (I32 i = 0; i < 7; i++) {
        if (!ObjectWrite(-1, files[i], data[i])) {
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
           !strcmp(o->kind, "folder") || !strcmp(o->kind, "document") || !strcmp(o->kind, "sprite"));
}

static Bool ObjectRead(class DeskObject *o, I32 parent, U8 *file)
{
    U8 path[GUI_PATH_MAX];
    U8 *ext = strrchr(file, '.');
    I32 n = strlen(file);
    Bool folder = file[n - 1] == '/';
    if (folder) {
        file[n - 1] = 0;
    }
    if (!ObjectPath(path, parent, file)) {
        return false;
    }
    o->parent = parent;
    o->directory = folder;
    strcpy(o->file, file);
    if (folder) {
        KFileStat dir;
        if (FileStat(path, &dir) || !dir.is_dir) {
            return false;
        }
        o->stamp = dir.stamp;
    }
    if (!folder && ext && ObjectEqual(ext, ".OBJ")) {
        KFileStat stat;
        if (FileStat(path, &stat) == 0 && ObjectParse(o, path)) {
            o->stamp = stat.stamp;
            return true;
        }
        o->error = "Malformed object";
        strcpy(o->kind, "invalid");
        o->id[0] = 0;
    } else {
        KFileStat file_info;
        if (!folder && FileStat(path, &file_info) == 0) {
            o->stamp = file_info.stamp;
        }
        strcpy(o->kind, folder ? "folder" : "document");
        if (!folder && ext && (ObjectEqual(ext, ".SPR") || ObjectEqual(ext, ".PX"))) {
            strcpy(o->kind, "sprite");
        }
        strcpy(o->id, "@");
        strcat(o->id, path + strlen(object_dir) + 1);
    }
    strcpy(o->icon, !strcmp(o->kind, "sprite") ? "paint" : "files");
    strcpy(o->label, file);
    strcpy(o->target, path);
    return true;
}

// Index the whole desktop tree. A duplicate invalidates every claimant,
// including the first one. Store slot + 1 so zero means an unused bucket.
#define OBJECT_BUCKETS (2 * OBJECT_LIMIT)
static I32 object_index[OBJECT_BUCKETS];

static I32 ObjectBucket(U8 *id)
{
    U32 h = 0;
    for (I32 i = 0; id[i]; i++) {
        h = 33 * h + CompleteLower(id[i]);
    }
    h &= OBJECT_BUCKETS - 1;
    while (object_index[h] && !ObjectEqual(objects[object_index[h] - 1].id, id)) {
        h = (h + 1) & (OBJECT_BUCKETS - 1);
    }
    return h;
}

static I32 ObjectFind(U8 *id)
{
    I32 slot = object_index[ObjectBucket(id)] - 1;
    return slot >= 0 && objects[slot].duplicate ? -2 : slot;
}

static U0 ObjectIndex()
{
    memset(object_index, 0, sizeof(object_index));
    for (I32 i = 0; i < object_count; i++) {
        if (!objects[i].id[0]) {
            continue;
        }
        I32 bucket = ObjectBucket(objects[i].id);
        I32 other = object_index[bucket] - 1;
        if (other >= 0) {
            objects[other].duplicate = true;
            objects[i].duplicate = true;
        } else {
            object_index[bucket] = i + 1;
        }
    }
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

// Breadth-first enumeration keeps siblings contiguous. No recursive
// directory buffers on the GUI stack and no filesystem calls on redraw.
static U8 object_names[OBJECT_LIMIT * (GUI_NAME_MAX + 2) + 1];

static Bool ObjectScan(I32 parent)
{
    I32 count = DirList(ObjectDirectory(parent), object_names, sizeof(object_names));
    if (count < 0 || count > OBJECT_LIMIT - object_count) {
        object_problem = count == KERR_NO_SPACE || count > 0 ? "Over 128 entries" : "Cannot read folder";
        return false;
    }
    U8 *s = object_names;
    for (I32 i = 0; i < count; i++) {
        U8 *end = strchr(s, '\n');
        *end = 0;
        class DeskObject *o = &objects[object_count++];
        memset(o, 0, sizeof(*o));
        if (!ObjectRead(o, parent, s)) {
            object_problem = "Check desktop paths";
            return false;
        }
        s = end + 1;
    }
    return true;
}

static U0 ObjectView(class GuiState *g, I32 parent, I32 selected)
{
    inspected = -1;
    held_object = -1;
    g->dirty |= GUI_DIRTY_CMDLINE;
    object_parent = parent;
    object_first = 0;
    while (object_first < object_count && objects[object_first].parent != parent) {
        object_first++;
    }
    object_end = object_first;
    while (object_end < object_count && objects[object_end].parent == parent) {
        object_end++;
    }
    object_start = object_first;
    if (selected >= object_first && selected < object_end) {
        object_start += (selected - object_first) / OBJECT_PAGE * OBJECT_PAGE;
    }
    DeskDirty(g);
}

static U0 ObjectRefresh(class GuiState *g)
{
    object_count = 0;
    object_problem = NULL;
    strcpy(object_dir, g->home);
    strcat(object_dir, "/DESKTOP");
    if (DirMake(object_dir) == 0) {
        ObjectSeed();
    }
    KFileStat root;
    desktop_stamp = FileStat(object_dir, &root) == 0 ? root.stamp : 0;
    for (I32 i = -1; i < object_count; i++) {
        if ((i < 0 || objects[i].directory) && !ObjectScan(i)) {
            object_count = 0;
            break;
        }
    }
    ObjectIndex();
    // Look up each edge once. Walking a chain then only follows indices.
    for (I32 i = 0; i < object_count; i++) {
        class DeskObject *o = &objects[i];
        if (o->duplicate) {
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
    ObjectView(g, -1, -1);
}

static I32 ObjectInspect(class GuiState *g, U8 *id)
{
    I32 slot = ObjectFind(id);
    if (slot < 0) {
        CmdlineMessage(g, slot == -2 ? "Duplicate ID " : "No desktop object ", id);
        return COMMAND_FAILED;
    }
    ObjectView(g, objects[slot].parent, slot);
    inspected = slot;
    return COMMAND_NO_PANE;
}

static I32 ObjectVisible()
{
    return DeskClamp(object_end - object_start, 0, OBJECT_PAGE);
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
