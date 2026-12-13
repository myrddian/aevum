/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "desktop.h"
#include "structures.h"
#include "../../gui/desktop_protocol.h"

#include <kernel.h>
#include <string.h>

typedef struct DesktopHandler {
    const char *type;
    const char *port;
    int32_t handle;
} DesktopHandler;

static DesktopHandler handlers[] = {
    {"SPRITE", "desk.sprite", 0}, {"DOCUMENT", "desk.document", 0},
    {"PROGRAM", "desk.program", 0}, {"FOLDER", "desk.folder", 0},
    {"CONSOLE", "desk.console", 0}, {"LISTENER", "desk.listener", 0}
};
#define HANDLERS (sizeof(handlers) / sizeof(handlers[0]))

static bool listener;
static uint32_t active;
static uint32_t event_stamp;
static const char *event_kind;

bool lisp_desktop_start(LispWorld *world)
{
    listener = lisp_load_source(world, "/LISP/DESKTOP.LSP");
    return listener;
}

bool lisp_desktop_listening(void)
{
    return active != 0;
}

/* Only an explicit specialization of DESKTOP-OPEN in a desktop Listener
 * takes a class port. Replacing that method preserves its queued events. */
LispValue lisp_desktop_method(LispWorld *world, const char *name, LispValue args)
{
    LispValue rest = args, method, type;
    DesktopHandler *handler = NULL;
    if (listener && lisp_take(world, &rest, &method) && lisp_named(world, method, "DESKTOP-OPEN") &&
        lisp_take(world, &rest, &type)) {
        for (uint32_t i = 0; i < HANDLERS; i++) {
            if (!handlers[i].handle && lisp_named(world, type, handlers[i].type)) {
                handler = &handlers[i];
                break;
            }
        }
    }
    if (handler != NULL) {
        int32_t port = PortCreate(handler->port);
        if (port < 0) {
            return lisp_error(world, "desktop-error: class port busy or unavailable");
        }
        handler->handle = port;
    }
    LispValue result = lisp_method_publish(world, name, args);
    if (handler != NULL) {
        if (world->error != NULL) {
            PortClose(handler->handle);
            handler->handle = 0;
        } else {
            active++;
        }
    }
    return result;
}

bool lisp_desktop_poll(void)
{
    static uint32_t next;
    for (uint32_t n = 0; n < HANDLERS; n++) {
        const DesktopHandler *handler = &handlers[next];
        int32_t port = handler->handle;
        next = next + 1 == HANDLERS ? 0 : next + 1;
        KMessage msg;
        if (port && MsgReceive(port, &msg, MSG_POLL) == 0) {
            if (msg.token) {
                msg.type = KERR_INVALID;
                msg.size = 0;
                MsgReply(msg.token, &msg);
            } else if (msg.type == DESKTOP_EVENT && msg.size == sizeof(event_stamp)) {
                event_kind = handler->port + strlen("desk.");
                memcpy(&event_stamp, msg.data, sizeof(event_stamp));
                return true;
            }
        }
    }
    return false;
}

static bool argument(LispWorld *world, LispValue *args, char *out, uint32_t capacity)
{
    LispValue value;
    if (!lisp_take(world, args, &value)) {
        return false;
    }
    const LispValue *s = lisp_object(world, value, LISP_STRING);
    if (s == NULL || !s[0] || s[0] >= capacity) {
        return false;
    }
    for (uint32_t i = 0; i < s[0]; i++) {
        if (s[i + 1] < 32 || s[i + 1] > 126) {
            return false;
        }
        out[i] = (char)s[i + 1];
    }
    out[s[0]] = 0;
    return true;
}

static LispValue snapshot(LispWorld *world, const DesktopRecord *r)
{
    const char *fields[] = {r->id, r->kind, r->path, r->target, r->label, r->resolved};
    const uint32_t sizes[] = {sizeof(r->id), sizeof(r->kind), sizeof(r->path),
                              sizeof(r->target), sizeof(r->label), sizeof(r->resolved)};
    LispValue list = LISP_NIL;
    for (uint32_t i = 6; i > 0; i--) {
        const char *field = fields[i - 1];
        if (field[sizes[i - 1] - 1]) {
            return lisp_error(world, "desktop-error: invalid object record");
        }
        LispValue value = lisp_string(world, field, strlen(field));
        if (world->error != NULL) {
            return LISP_NIL;
        }
        list = lisp_cons(world, value, list);
    }
    return list;
}

static int32_t exchange(uint32_t action, DesktopRecord *r)
{
    int32_t port = PortFind(DESKTOP_PORT);
    if (port < 0) {
        return port;
    }
    int32_t handle = ShmCreate(sizeof(*r));
    if (handle < 0) {
        return handle;
    }
    DesktopRecord *shared = ShmMap(handle, 0, sizeof(*r));
    int32_t result = KERR_INVALID;
    if (shared != NULL) {
        memcpy(shared, r, sizeof(*r));
        KMessage msg;
        msg.type = action;
        msg.size = sizeof(handle);
        memcpy(msg.data, &handle, sizeof(handle));
        result = MsgSend(port, &msg, &msg);
        if (result == 0) {
            result = (int32_t)msg.type;
            if (result == 0) {
                memcpy(r, shared, sizeof(*r));
            }
        }
    }
    ShmClose(handle);
    return result;
}

LispValue lisp_desktop_call(LispWorld *world, const char *name, LispValue args)
{
    (void)name;
    LispValue op;
    if (!lisp_take(world, &args, &op)) {
        return lisp_error(world, "program-error: expected desktop operation");
    }
    DesktopRecord r;
    memset(&r, 0, sizeof(r));
    uint32_t action;
    if (lisp_named(world, op, "EVENT")) {
        action = DESKTOP_EVENT;
        r.stamp = event_stamp;
        event_stamp = 0;
    } else {
        if (!argument(world, &args, r.id, sizeof(r.id))) {
            return lisp_error(world, "type-error: expected desktop ID string");
        }
        if (lisp_named(world, op, "ADD-SPRITE") && argument(world, &args, r.target, sizeof(r.target))) {
            action = DESKTOP_ADD_SPRITE;
        } else if (lisp_named(world, op, "FIND")) {
            action = DESKTOP_FIND;
        } else if (lisp_named(world, op, "OPEN")) {
            action = DESKTOP_OPEN;
        } else if (lisp_named(world, op, "INSPECT")) {
            action = DESKTOP_INSPECT;
        } else if (lisp_named(world, op, "EDIT")) {
            action = DESKTOP_EDIT;
        } else if (lisp_named(world, op, "SHADOW") && argument(world, &args, r.folder, sizeof(r.folder))) {
            action = DESKTOP_SHADOW;
        } else {
            return lisp_error(world, "program-error: invalid desktop request");
        }
    }
    if (args != LISP_NIL) {
        return lisp_error(world, "program-error: excess desktop arguments");
    }
    int32_t result = exchange(action, &r);
    if (result == KERR_NOT_FOUND && (action == DESKTOP_FIND || action == DESKTOP_EVENT)) {
        return LISP_NIL;
    }
    if (result != 0) {
        return lisp_error(world, result == KERR_BUSY ? "desktop-error: GUI busy" :
                          "desktop-error: missing, changed or unsuitable object");
    }
    if (action == DESKTOP_EVENT && (!event_kind || strncmp(r.kind, event_kind, sizeof(r.kind)))) {
        return LISP_NIL;
    }
    return snapshot(world, &r);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
