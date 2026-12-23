/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The GUI's copy of the class list, which the object server holds (spec/abi/objects-v1.md). The GUI
// only posts to the server and never waits for it: a watch request carries a shared range, and the
// server's events come to the service port (ServiceDrain). One request is open at a time, and the GUI
// holds its range only until the list comes, the server's port goes or REGISTRY_WAIT seconds pass.
// Any program can post an event, so one counts only for the open request, and its list is checked.
#include "../libobj/protocol.h"

#define REGISTRY_WAIT 5 // turns, so seconds: how long a request stays open, and an outage unsaid

static ObjClassTable registry;   // the last list taken; its generation is 0 until there is one
static I32 registry_from;        // the port of the server that it came from
static I32 registry_port;        // the port that the last request went to
static I32 registry_range;       // the open request's range, or 0
static I32 registry_open;        // the turns it has been open
static I32 registry_missing;     // the turns without a list from the server there is now
static Bool registry_changed;    // that server has a later list
static Bool registry_rescan;     // a rescan is still to be posted: no server, or its port was full
static U8 registry_note[64];     // a message that waits for the bar
static U32 registry_noted;       // the message_at of the last one shown

static U0 RegistryClose()
{
    ShmClose(registry_range);
    registry_range = 0;
}

// Shows the waiting message, once no other message has the bar and nobody types in the Run box. A
// person's own action is so never hidden by a list that it did not ask for or that came late.
static U0 RegistrySay(class GuiState *g)
{
    Bool taken = g->cmdline_message[0] && g->message_at != registry_noted;

    if (registry_note[0] && !taken && !g->cmdline_focus && !g->lent) {
        CmdlineMessage(g, registry_note, "");
        registry_noted = g->message_at;
        registry_note[0] = 0;
    }
}

// Posts a watch request to the server at port, unless one is open or its list is already here. One
// that cannot be posted is tried again at the next turn.
static U0 RegistryAsk(I32 port)
{
    ObjClassWatch watch;
    KMessage msg;

    if (registry_range || port <= 0 || (port == registry_from && !registry_changed)) {
        return;
    }
    memset(&watch, 0, sizeof(watch));
    watch.out.handle = ShmCreate(sizeof(ObjClassTable));
    watch.out.size = sizeof(ObjClassTable);
    watch.port = service_port;
    if (watch.out.handle <= 0) {
        return;
    }
    registry_range = watch.out.handle;
    registry_port = port;
    registry_open = 0;
    memset(&msg, 0, sizeof(msg));
    msg.type = OBJ_CLASS_WATCH;
    msg.size = sizeof(watch);
    memcpy(msg.data, &watch, sizeof(watch));
    if (MsgSend(port, &msg, NULL) != 0) {
        RegistryClose();
    }
}

// Copies the list at from and ends its strings, whatever they hold. Another program may still write to it,
// so its generation and count are the ones that RegistryTake checked.
static U0 RegistryCopy(ObjClassTable *from, U32 generation, U32 count)
{
    ObjClassInfo *c;

    memcpy(&registry, from, sizeof(registry));
    registry.generation = generation;
    registry.count = count;
    registry.problem[sizeof(registry.problem) - 1] = 0;
    for (c = registry.classes; c < registry.classes + count; c++) {
        c->name[sizeof(c->name) - 1] = 0;
        c->label[sizeof(c->label) - 1] = 0;
        c->icon[sizeof(c->icon) - 1] = 0;
        c->code[sizeof(c->code) - 1] = 0;
        c->interfaces[sizeof(c->interfaces) - 1] = 0;
        c->files[sizeof(c->files) - 1] = 0;
    }
}

// Takes the list that answers the open request. One that no server writes leaves the request open. A
// server whose places are all held says "changed" without a rescan, so the list can be the same one.
static U0 RegistryTake(class GuiState *g)
{
    ObjClassTable *from = ShmMap(registry_range, 0, sizeof(ObjClassTable));
    U32 generation;
    U32 count;

    if (from == NULL) {
        return;
    }
    generation = from->generation;
    count = from->count;
    if (generation == 0 || count > OBJ_CLASSES_MAX) {
        return;
    }
    if (registry_port != registry_from || generation != registry.generation) {
        RegistryCopy(from, generation, count);
        "GUI classes %u generation %u\n", count, generation;
        strcpy(registry_note, registry.problem);
    }
    registry_from = registry_port;
    registry_changed = false;
    registry_missing = 0;
    RegistryClose();
    RegistrySay(g);
}

// A post to the service port. While a request is open "changed" adds nothing: the server posts it
// before that request's list, which then has the change, or after it, when the request is closed.
static U0 RegistryEvent(class GuiState *g, KMessage *msg)
{
    I32 handle;

    if (msg->type == OBJ_EVENT_CHANGED && msg->size == 0) {
        registry_changed = true;
        RegistryAsk(PortFind(OBJ_SERVICE));
    } else if (msg->type == OBJ_EVENT_TABLE && msg->size == sizeof(handle) && registry_range) {
        memcpy(&handle, msg->data, sizeof(handle));
        if (handle == registry_range) {
            RegistryTake(g);
        }
    }
}

// Has the server read the class files again. It then posts that the list changed. What cannot be posted
// stays due. That holds for a server that is not there too: it reads the files before it makes its port,
// so the next one may have read them already.
static U0 RegistryRefresh()
{
    I32 port = PortFind(OBJ_SERVICE);
    KMessage msg;

    memset(&msg, 0, sizeof(msg));
    msg.type = OBJ_CLASS_RESCAN;
    registry_rescan = port <= 0 || MsgSend(port, &msg, NULL) != 0;
}

// Once a second, also while a program has the screen. A request that the server never answers, as
// when all its places are held, is given up for a new one.
static U0 RegistryTurn(class GuiState *g)
{
    I32 port;

    if (service_port < 0) {
        return;
    }
    port = PortFind(OBJ_SERVICE);
    if (registry_range && (port != registry_port || ++registry_open >= REGISTRY_WAIT)) {
        RegistryClose();
    }
    if (registry_rescan) {
        RegistryRefresh();
    }
    RegistryAsk(port);
    if (port > 0 && port == registry_from) {
        registry_missing = 0;
    } else if (registry_missing < REGISTRY_WAIT) {
        registry_missing++;
        if (registry_missing == REGISTRY_WAIT && service_named) {
            strcpy(registry_note, port > 0 ? "Object server not answering" : "Object server not running");
        }
    }
    RegistrySay(g);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
