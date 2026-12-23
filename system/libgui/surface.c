/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "protocol.h"

/* Surfaces: a window's images in the desktop's video memory. The pixels go over in a shared range that
 * lasts only until the desktop has replied. */

static bool open(const GuiWindow *w)
{
    return w && w->base && *(volatile uint32_t *)w->base == 0;
}

static int32_t ask(GuiWindow *w, uint32_t op, const void *payload, uint32_t bytes)
{
    KMessage msg = {0};
    msg.type = op;
    msg.size = bytes;
    memcpy(msg.data, payload, bytes);
    int32_t result = gui_ask(w->service, &msg);
    return result < 0 ? result : (int32_t)msg.type;
}

static bool side_ok(int32_t n)
{
    return n >= 1 && n <= GUI_SURFACE_SIDE;
}

/* The bytes of a row as they are sent. */
static int32_t whole_words(int32_t width)
{
    return (width + 3) & ~3;
}

static int32_t range(int32_t width, int32_t height, uint8_t **base)
{
    uint32_t bytes = (uint32_t)(whole_words(width) * height);
    int32_t handle = ShmCreate(bytes);
    if (handle < 0) {
        return handle;
    }
    *base = ShmMap(handle, 0, bytes);
    if (!*base) {
        ShmClose(handle);
        return KERR_NO_SPACE;
    }
    return handle;
}

static int32_t give(GuiWindow *w, int32_t handle, int32_t width, int32_t height)
{
    uint32_t bytes = (uint32_t)(whole_words(width) * height);
    GuiSurfaceLoad request = {w->handle, GUI_KIND_PIXMAP, {handle, 0, bytes}, width, height};
    int32_t result = ask(w, GUI_SURFACE_LOAD, &request, sizeof request);
    ShmClose(handle);
    return result;
}

int32_t gui_surface_load(GuiWindow *w, const uint8_t *pixels, int32_t stride, int32_t width, int32_t height)
{
    uint8_t *to;
    if (!open(w) || !pixels || !side_ok(width) || !side_ok(height) || stride < width) {
        return KERR_INVALID;
    }
    int32_t handle = range(width, height, &to);
    if (handle < 0) {
        return handle;
    }
    for (int32_t y = 0; y < height; y++) {
        memcpy(to + y * whole_words(width), pixels + y * stride, (uint32_t)width);
    }
    return give(w, handle, width, height);
}

int32_t gui_surface_file(GuiWindow *w, const char *path, uint32_t offset, int32_t width, int32_t height)
{
    uint8_t *to;
    if (!open(w) || !path || !side_ok(width) || !side_ok(height) || width % 4) {
        return KERR_INVALID;
    }
    int32_t handle = range(width, height, &to);
    if (handle < 0) {
        return handle;
    }
    /* FileReadAt returns the whole file's size. */
    uint32_t bytes = (uint32_t)(width * height);
    int32_t size = FileReadAt(path, to, bytes, offset);
    if (size < 0 || (uint32_t)size < offset || (uint32_t)size - offset < bytes) {
        ShmClose(handle);
        return size < 0 ? size : KERR_INVALID;
    }
    return give(w, handle, width, height);
}

int32_t gui_surface_free(GuiWindow *w, int32_t surface)
{
    if (!open(w)) {
        return KERR_INVALID;
    }
    GuiSurfaceFree request = {w->handle, surface};
    return ask(w, GUI_SURFACE_FREE, &request, sizeof request);
}

int32_t gui_surface_stock(GuiWindow *w, uint32_t which, GuiSurfaceInfo *info)
{
    KMessage msg = {0};
    if (!open(w) || !info) {
        return KERR_INVALID;
    }
    msg.type = GUI_SURFACE_STOCK;
    msg.size = sizeof which;
    memcpy(msg.data, &which, sizeof which);
    int32_t result = gui_ask(w->service, &msg);
    result = result < 0 ? result : (int32_t)msg.type;
    if (result == 0 && msg.size < sizeof *info) {
        result = KERR_INVALID;
    }
    if (result == 0) {
        memcpy(info, msg.data, sizeof *info);
    }
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
