/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#include <string.h>

#include "protocol.h"
#include "window_state.h"

/* The toolbar icon atlas (spec/abi/libgui-v1.md): a 32-bit little-endian count, then that many
 * KIT_ICON_SIZE squared bitmaps of palette indices. One copy serves every theme. */
#define ICON_BYTES (KIT_ICON_SIZE * KIT_ICON_SIZE)
#define ATLAS_MAX 32

static uint8_t atlas[4 + ATLAS_MAX * ICON_BYTES];
static uint32_t atlas_count;
static bool atlas_tried;

static void atlas_load(void)
{
    int32_t size;
    uint32_t count;

    atlas_tried = true;
    size = FileRead(KIT_ICON_ATLAS, atlas, sizeof atlas);
    if (size < 4 || (uint32_t)size > sizeof atlas) {
        return;
    }
    count = (uint32_t)atlas[0] | (uint32_t)atlas[1] << 8 | (uint32_t)atlas[2] << 16 |
            (uint32_t)atlas[3] << 24;
    if (count > ATLAS_MAX || (uint32_t)size != 4 + count * ICON_BYTES) {
        return;
    }
    atlas_count = count;
}

int32_t kit_theme_parse(const uint8_t *data, int32_t size, struct KitTheme *out)
{
    if (size < (int32_t)GUI_THEME_REPLY_BYTES) {
        return KERR_INVALID;
    }
    memcpy(out->role, data, KIT_ROLES);
    memcpy(&out->stamp, data + KIT_ROLES, sizeof out->stamp);
    out->has_text = size >= (int32_t)GUI_THEME_REPLY_TEXT_BYTES;
    if (out->has_text) {
        memcpy(out->text, data + GUI_THEME_REPLY_BYTES, sizeof out->text);
    }
    return 0;
}

int32_t kit_theme_ask(GuiWindow *w, struct KitTheme *out, bool wait)
{
    KMessage msg;
    int32_t service = w && w->service > 0 ? w->service : PortFind(GUI_SERVICE);
    int32_t result;

    if (!out) {
        return KERR_INVALID;
    }
    if (service < 0) {
        return service;
    }
    memset(&msg, 0, sizeof msg);
    msg.type = GUI_THEME_GET;
    result = wait ? gui_ask(service, &msg) : MsgSend(service, &msg, &msg);
    if (result == 0) {
        result = (int32_t)msg.type;
    }
    if (result == 0) {
        result = kit_theme_parse(msg.data, (int32_t)msg.size, out);
    }
    if (result != 0) {
        return result;
    }
    if (!atlas_tried) {
        atlas_load();
    }
    out->icons = atlas_count ? atlas + 4 : 0;
    out->icon_count = atlas_count;
    return 0;
}

int32_t kit_theme_load(GuiWindow *w, struct KitTheme *out)
{
    return kit_theme_ask(w, out, true);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
