/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The class registry (gui.v1 type 16, spec/abi/libgui-v1.md): the object classes the desktop
// knows, so that a program can ask which it may create. This round they are LIBKIT's built-in
// classes, whose code each application links (GUI_CLASS_IN_APP), at object table version 1.
// GUI_CLASSES names a range of exactly GUI_CLASS_MAX records, which the GUI fills, zeroing the rest,
// then releases its mapping before replying with the count. Like GUI_MENU_SET it refuses a range
// that is a window, launch record or clipboard item, since releasing it would drop that mapping.

#define REGISTRY_COUNT 14
#define REGISTRY_VERSION 1 // LIBKIT's KIT_OBJECT_V1

static U8 *registry_names[REGISTRY_COUNT] = {
    "Stack", "Split", "Tabs", "Label", "Button", "IconBar", "Tooltip", "ScrollBar", "StatusLine",
    "Tree", "List", "TextField", "Dialog", "FileDialog"
};

static I32 ClassesQuery(class GuiState *g, KMessage *msg)
{
    KSharedRange range;
    GuiClass *out;

    if (msg->size != sizeof(range)) {
        msg->size = 0;
        return KERR_INVALID;
    }
    memcpy(&range, msg->data, sizeof(range));
    msg->size = 0;
    if (range.handle <= 0 || range.size != GUI_CLASS_MAX * sizeof(GuiClass) || SurfaceInUse(g, range.handle)) {
        return KERR_INVALID;
    }
    out = ShmMap(range.handle, range.offset, range.size);
    if (out == NULL) {
        return KERR_INVALID;
    }
    memset(out, 0, range.size);
    for (I32 i = 0; i < REGISTRY_COUNT; i++) {
        strcpy(out[i].name, registry_names[i]);
        out[i].version = REGISTRY_VERSION;
        out[i].where = GUI_CLASS_IN_APP;
    }
    ShmClose(range.handle);
    return REGISTRY_COUNT;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
