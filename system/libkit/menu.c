/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#include <stdlib.h>
#include <string.h>

#include "protocol.h"

/* A window's menus as the desktop reads them (gui.v1 type 15, spec/abi/libgui-v1.md): records of
 * GuiMenuItem in bar order, each title followed by its items. */
struct KitMenu {
    uint32_t count;
    bool titled; /* a title has been added, so items may follow */
    GuiMenuItem items[GUI_MENU_MAX];
};

static void copy_text(char *out, const char *text, uint32_t size)
{
    uint32_t n = text ? (uint32_t)strlen(text) : 0;

    if (n >= size) {
        n = size - 1;
    }
    memcpy(out, text ? text : "", n);
    out[n] = 0;
}

static void add(KitMenu *m, uint8_t depth, uint8_t flags, const char *label, const char *key, int32_t command)
{
    GuiMenuItem *item;

    if (!m || m->count >= GUI_MENU_MAX || (depth && !m->titled)) {
        return;
    }
    item = &m->items[m->count++];
    memset(item, 0, sizeof *item);
    item->depth = depth;
    item->flags = flags;
    item->command = command & 0xFFFFFF;
    copy_text(item->label, label, GUI_MENU_LABEL);
    copy_text(item->key, key, GUI_MENU_KEY);
}

KitMenu *kit_menu_begin(const char *app_name)
{
    KitMenu *m = malloc(sizeof *m);

    if (!m) {
        return NULL;
    }
    m->count = 0;
    m->titled = false;
    if (app_name && *app_name) {
        add(m, 0, GUI_MENU_APP, app_name, "", 0);
    }
    return m;
}

void kit_menu_title(KitMenu *m, const char *label)
{
    if (m && label && *label) {
        m->titled = m->count < GUI_MENU_MAX;
        add(m, 0, 0, label, "", 0);
    }
}

void kit_menu_item(KitMenu *m, const char *label, const char *key, int32_t command, uint32_t flags)
{
    add(m, 1, (uint8_t)(flags & (KIT_MENU_DISABLED | KIT_MENU_CHECKED)), label, key, command);
}

void kit_menu_separator(KitMenu *m)
{
    add(m, 1, GUI_MENU_SEPARATOR, "", "", 0);
}

void kit_menu_free(KitMenu *m)
{
    free(m);
}

/* Copies the tree into a fresh range, names it in the request and releases it after the reply: the
 * desktop has taken its own copy by then. */
static int32_t post(KitWindow *kw, const KitMenu *m)
{
    GuiWindow *w = kit_window_gui(kw);
    uint32_t bytes = 4 + m->count * sizeof(GuiMenuItem);
    GuiMenuSet request;
    KMessage msg;
    int32_t result;
    uint8_t *base;
    int32_t handle = ShmCreate(bytes);

    if (handle < 0) {
        return handle;
    }
    base = ShmMap(handle, 0, bytes);
    if (!base) {
        ShmClose(handle);
        return KERR_NOT_FOUND;
    }
    memcpy(base, &m->count, 4);
    memcpy(base + 4, m->items, m->count * sizeof(GuiMenuItem));
    request.window = w->handle;
    request.tree.handle = handle;
    request.tree.offset = 0;
    request.tree.size = bytes;
    memset(&msg, 0, sizeof msg);
    msg.type = GUI_MENU_SET;
    msg.size = sizeof request;
    memcpy(msg.data, &request, sizeof request);
    result = MsgSend(w->service, &msg, &msg);
    ShmClose(handle);
    return result < 0 ? result : (int32_t)msg.type;
}

int32_t kit_menu_send(KitWindow *kw, KitMenu *m)
{
    if (!kw) {
        kit_menu_free(m);
        return KERR_INVALID;
    }
    if (!m) {
        return KERR_INVALID;
    }
    kit_window_keep_menu(kw, m);
    return post(kw, m);
}

void kit_menu_enable(KitWindow *kw, int32_t command, bool on)
{
    KitMenu *m = kit_window_menu(kw);
    bool changed = false;

    if (!m) {
        return;
    }
    command &= 0xFFFFFF;
    for (uint32_t i = 0; i < m->count; i++) {
        GuiMenuItem *item = &m->items[i];
        uint8_t flags = (uint8_t)(on ? item->flags & ~GUI_MENU_DISABLED : item->flags | GUI_MENU_DISABLED);
        if (item->depth == 1 && !(item->flags & GUI_MENU_SEPARATOR) && item->command == command &&
            flags != item->flags) {
            item->flags = flags;
            changed = true;
        }
    }
    if (changed) {
        post(kw, m);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
