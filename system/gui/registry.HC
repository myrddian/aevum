/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The class registry (gui.v1 types 19 to 21, spec/abi/libgui-v1.md): the object classes that the
// files of /SYS/CLASSES describe, read into memory by a scan (class_scan.HC). Lookups and lists
// come from memory and never read the disk.

// The class called name, or NULL. It stays until the next scan.
static GuiClassInfo *ClassFind(U8 *name)
{
    I32 i;

    for (i = 0; i < class_count; i++) {
        if (strcmp(class_table[i].name, name) == 0) {
            return &class_table[i];
        }
    }
    return NULL;
}

// Maps a reply's range, which must be exactly bytes and no window, launch record or clipboard item:
// its address, or NULL. ShmClose releases it.
static GuiClassInfo *ClassMap(class GuiState *g, KSharedRange *range, U32 bytes)
{
    if (range->handle <= 0 || range->size != bytes || SurfaceInUse(g, range->handle)) {
        return NULL;
    }
    return ShmMap(range->handle, range->offset, bytes);
}

// Type 19: the records, zeroes after them, into a range of GUI_CLASSES_MAX. Returns the count.
static I32 ClassList(class GuiState *g, KMessage *msg)
{
    KSharedRange range;
    GuiClassInfo *out;

    if (msg->size != sizeof(range)) {
        return KERR_INVALID;
    }
    memcpy(&range, msg->data, sizeof(range));
    out = ClassMap(g, &range, GUI_CLASSES_MAX * sizeof(GuiClassInfo));
    if (out == NULL) {
        return KERR_INVALID;
    }
    memset(out, 0, range.size);
    memcpy(out, class_table, class_count * sizeof(GuiClassInfo));
    ShmClose(range.handle);
    return class_count;
}

// Type 20: the named class's record. Returns 0 or KERR_NOT_FOUND.
static I32 ClassLookup(class GuiState *g, KMessage *msg)
{
    GuiClassFind wanted;
    GuiClassInfo *out;
    GuiClassInfo *found;

    if (msg->size != sizeof(wanted)) {
        return KERR_INVALID;
    }
    memcpy(&wanted, msg->data, sizeof(wanted));
    if (!memchr(wanted.name, 0, sizeof(wanted.name))) {
        return KERR_INVALID;
    }
    out = ClassMap(g, &wanted.out, sizeof(GuiClassInfo));
    if (out == NULL) {
        return KERR_INVALID;
    }
    found = ClassFind(wanted.name);
    if (found) {
        memcpy(out, found, sizeof(GuiClassInfo));
    }
    ShmClose(wanted.out.handle);
    return found ? 0 : KERR_NOT_FOUND;
}

// The three registry requests, types 19 to 21.
static I32 ClassRequest(class GuiState *g, KMessage *msg)
{
    if (msg->type == GUI_CLASS_LIST) {
        return ClassList(g, msg);
    }
    if (msg->type == GUI_CLASS_FIND) {
        return ClassLookup(g, msg);
    }
    if (msg->size != 0) {
        return KERR_INVALID;
    }
    ClassesLoad(g);
    return class_count;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
