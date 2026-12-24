/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// GUI owns the catalogue. No caller can supply a launch path, a pane
// number or a method body. Mutations and opens always resolve a live ID.
static I32 desktop_port;

static U0 DesktopStart()
{
    desktop_port = PortCreate(DESKTOP_PORT);
    if (desktop_port < 0) {
        "GUI desktop port error %d\n", desktop_port;
    }
}

static I32 DesktopFolder(U8 *folder)
{
    if (!strcmp(folder, "/")) {
        return -1;
    }
    for (I32 i = 0; i < object_count; i++) {
        if (objects[i].directory && ObjectEqual(objects[i].id + 1, folder)) {
            return i;
        }
    }
    return -2;
}

static I32 DesktopLookup(DesktopRecord *r, U32 action)
{
    if (action == DESKTOP_EVENT) {
        for (I32 i = 0; i < object_count; i++) {
            if (r->stamp && objects[i].stamp == r->stamp) {
                return i;
            }
        }
        return -1;
    }
    return ObjectFind(r->id);
}

// Only the GUI chooses the descriptor's directory and class. The caller
// supplies a short identifier and an existing absolute sprite asset path.
static I32 DesktopAddSprite(class GuiState *g, DesktopRecord *r)
{
    if (!*r->id || strlen(r->id) > GUI_NAME_MAX - 4 || object_count >= OBJECT_LIMIT ||
        object_problem || ObjectFind(r->id) != -1 || !FolderUnchanged(-1)) {
        return KERR_INVALID;
    }
    for (U8 *p = r->id; *p; p++) {
        U8 c = CompleteLower(*p);
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_' && c != '-') {
            return KERR_INVALID;
        }
    }
    KFileStat stat;
    U8 *ext = strrchr(r->target, '.');
    if (!ext || (!ObjectEqual(ext, ".SPR") && !ObjectEqual(ext, ".PX")) ||
        r->target[0] != '/' || FileStat(r->target, &stat) || stat.is_dir) {
        return KERR_INVALID;
    }
    U8 file[GUI_NAME_MAX + 1];
    strcpy(file, r->id);
    strcat(file, ".OBJ");
    U8 data[OBJECT_BYTES];
    strcpy(data, "ID=");
    strcat(data, r->id);
    strcat(data, "\nCLASS=sprite\nNAME=");
    strcat(data, r->id);
    strcat(data, "\nICON=paint\nTARGET=");
    strcat(data, r->target);
    strcat(data, "\n");
    if (!ObjectWrite(-1, file, data)) {
        return KERR_IO;
    }
    ObjectRefresh(g);
    I32 added = ObjectFind(r->id);
    if (added >= 0) {
        ObjectView(g, -1, added);
    }
    return added;
}

static I32 DesktopAction(class GuiState *g, U32 action, DesktopRecord *r)
{
    if (!ON_DESK(g) || g->lent || g->asking) {
        return KERR_BUSY;
    }
    if (action == DESKTOP_ADD_SPRITE) {
        return swallow || capture_port ? KERR_BUSY : DesktopAddSprite(g, r);
    }
    I32 slot = DesktopLookup(r, action);
    if (slot < 0) {
        return slot == -2 ? KERR_EXISTS : KERR_NOT_FOUND;
    }
    class DeskObject *o = &objects[slot];
    if (o->error || !FolderUnchanged(slot)) {
        return KERR_INVALID;
    }
    if (action == DESKTOP_FIND || action == DESKTOP_EVENT) {
        return slot;
    }
    if (swallow || capture_port || !FolderUnchanged(o->resolved)) {
        return KERR_BUSY;
    }
    if (action == DESKTOP_INSPECT) {
        ObjectView(g, o->parent, slot);
        CmdlineFocus(g, false);
        if (PropsOpen(g, slot) == COMMAND_FAILED) {
            return KERR_NO_SPACE;
        }
    } else if (action == DESKTOP_SHADOW) {
        I32 parent = DesktopFolder(r->folder);
        return parent == -2 ? KERR_NOT_FOUND : ObjectShadow(g, slot, parent);
    } else if (action == DESKTOP_OPEN || action == DESKTOP_EDIT) {
        if (action == DESKTOP_EDIT && strcmp(objects[o->resolved].kind, "sprite") &&
            strcmp(objects[o->resolved].kind, "document")) {
            return KERR_INVALID;
        }
        I32 result = ObjectDefault(g, o->resolved);
        if (result < 0) {
            return result;
        }
    } else {
        return KERR_INVALID;
    }
    return slot;
}

static I32 DesktopRequest(class GuiState *g, KMessage *msg)
{
    Bool entry = msg->type >= DESKTOP_READ && msg->type <= DESKTOP_ACTIVATE;
    I32 handle;
    if (msg->size != sizeof(handle)) {
        return KERR_INVALID;
    }
    memcpy(&handle, msg->data, sizeof(handle));
    // ShmClose must never drop an existing pane or clipboard reference.
    if (handle <= 0 || handle == clipboard.handle) {
        return KERR_INVALID;
    }
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && (handle == p->shared_id || handle == p->control)) {
            return KERR_INVALID;
        }
    }
    DesktopRecord *shared = ShmMap(handle, 0, entry ? sizeof(DesktopEntry) : sizeof(DesktopRecord));
    if (!shared) {
        return KERR_INVALID;
    }
    if (entry) {
        I32 result = EntryRequest(g, msg->type, (DesktopEntry *)shared);
        ShmClose(handle);
        return result;
    }
    DesktopRecord r;
    memcpy(&r, shared, sizeof(r));
    I32 slot = KERR_INVALID;
    if (!r.id[sizeof(r.id) - 1] && !r.folder[sizeof(r.folder) - 1] && !r.target[sizeof(r.target) - 1]) {
        slot = DesktopAction(g, msg->type, &r);
    }
    if (slot >= 0) {
        class DeskObject *o = &objects[slot];
        memset(&r, 0, sizeof(r));
        strcpy(r.id, o->id);
        strcpy(r.kind, o->kind);
        strcpy(r.label, o->label);
        strcpy(r.target, o->target);
        strcpy(r.resolved, objects[o->resolved].id);
        ObjectPath(r.path, o->parent, o->file);
        r.stamp = o->stamp;
        memcpy(shared, &r, sizeof(r));
    }
    ShmClose(handle);
    return slot < 0 ? slot : 0;
}

static U0 DesktopDrain(class GuiState *g)
{
    KMessage msg;
    // A command may launch a task or rescan the tree. Take one per frame.
    if (desktop_port > 0 && MsgReceive(desktop_port, &msg, MSG_POLL) == 0 && msg.token) {
        msg.type = DesktopRequest(g, &msg);
        msg.size = 0;
        MsgReply(msg.token, &msg);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
