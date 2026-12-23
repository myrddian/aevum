/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */


#include <aevum.h>
#include <string.h>

#include "../../../system/gui/desktop_protocol.h"
#include "../../../system/libgui/protocol.h"
#include "class_probe.h"

/* The class probe's verb handles. The desktop holds a shared range once, however often it maps it, so a
 * request that took a range it already holds would later close it under its other user. Each request
 * here names such a range: it must be refused and the range still held. */

#define SIDE 64
#define IMAGE (SIDE * SIDE)

static int32_t own; /* the probe's window */

/* Whether the desktop holds the range, which the probe does not. */
static bool held(int32_t handle)
{
    if (!ShmMap(handle, 0, 1)) {
        return false;
    }
    ShmClose(handle);
    return true;
}

static void refused(const char *name, int32_t result, int32_t handle)
{
    expect(name, result == KERR_INVALID && held(handle));
}

static int32_t open_kit(uint32_t type, int32_t events, int32_t handle)
{
    GuiOpenKit kit = {events, handle, SIDE, SIDE, SIDE, SIDE, "Handles"};

    return send(GUI_SERVICE, type, &kit, sizeof kit);
}

static int32_t draw(int32_t handle)
{
    GuiDraw request = {own, GUI_HEADER_BYTES + IMAGE, {handle, 0, 4}, 0};

    return send(GUI_SERVICE, GUI_DRAW, &request, sizeof request);
}

/* The requests that read a range and let it go, or keep it for the clipboard. */
static void refuse_read(int32_t handle)
{
    GuiMenuSet menu = {own, {handle, 0, 4}};
    GuiSurfaceLoad load = {own, GUI_KIND_PIXMAP, {handle, 0, 16}, 4, 4};
    GuiClipOffer offer = {handle, 1, {{1, 16}}};

    refused("menu", send(GUI_SERVICE, GUI_MENU_SET, &menu, sizeof menu), handle);
    refused("surface", send(GUI_SERVICE, GUI_SURFACE_LOAD, &load, sizeof load), handle);
    refused("console", send(GUI_SERVICE, GUI_CONSOLE_OPEN, &handle, sizeof handle), handle);
    refused("desktop", send(DESKTOP_PORT, DESKTOP_FIND, &handle, sizeof handle), handle);
    refused("clipboard", send(GUI_SERVICE, GUI_CLIP_SET, &offer, sizeof offer), handle);
}

static void refuse_window(int32_t events, int32_t handle)
{
    GuiOpenRequest plain = {events, handle, SIDE, SIDE, "Handles"};
    GuiImages images = {0, handle, SIDE, SIDE};

    refused("open", send(GUI_SERVICE, GUI_OPEN, &plain, sizeof plain), handle);
    refused("open_kit", open_kit(GUI_OPEN_KIT, events, handle), handle);
    refused("open_drawable", open_kit(GUI_OPEN_DRAWABLE, events, handle), handle);
    own = ShmCreate(GUI_HEADER_BYTES + 2 * IMAGE);
    expect("own_window", open_kit(GUI_OPEN_KIT, events, own) == 0);
    images.old_handle = own;
    refused("images", send(GUI_SERVICE, GUI_IMAGES, &images, sizeof images), handle);
    refused("draw", draw(handle), handle);
}

/* The range of the desktop's open watch request, then the window's own command buffer. The first is
 * answered last, so a window that had taken it would lose its images here. */
void handles(void)
{
    ObjClassWatch watch;
    char name[PORT_NAME_SIZE];
    int32_t events;
    int32_t port;
    int32_t list = ShmCreate(GUI_DRAW_BYTES);

    gui_mailbox(name, (uint32_t)TaskId());
    events = PortCreate(name);
    port = PortCreate(OBJ_SERVICE);
    if (events < 0 || port < 0 || !asked(port, &watch)) {
        Print("FAIL handles %d %d\n", events, port);
        return;
    }
    refuse_window(events, watch.out.handle);
    refuse_read(watch.out.handle);
    expect("range_closed", answer(&watch));
    draw(list); /* binds the buffer, whatever the list holds */
    ShmClose(list);
    refuse_read(list);
    expect("closes", send(GUI_SERVICE, GUI_CLOSE, &own, sizeof own) == 0);
    expect("buffer_closed", !held(list));
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
