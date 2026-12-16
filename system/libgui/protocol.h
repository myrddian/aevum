/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef CONS32_GUI_PROTOCOL_H
#define CONS32_GUI_PROTOCOL_H

#include <cons32_gui.h>
#include <string.h>

#define GUI_SERVICE "gui.v1"
#define GUI_OPEN 1u
#define GUI_PRESENT 2u
#define GUI_CLOSE 3u
#define GUI_CONSOLE_OPEN 4u
#define GUI_CONSOLE_FOCUS 5u
#define GUI_CONSOLE_CLOSE 6u
#define GUI_CLIP_SET 7u
#define GUI_CLIP_GET 8u
#define GUI_CLIP_LIST 9u
#define GUI_CLIP_CLEAR 10u
#define GUI_PRESENT_RECT 11u
/* No payload. The reply carries GUI_THEME_ROLES role bytes, each a palette index, then the theme's
 * 32-bit stamp, which changes at each theme switch. */
#define GUI_THEME_GET 12u
#define GUI_THEME_ROLES 16u
#define GUI_THEME_REPLY_BYTES (GUI_THEME_ROLES + 4u)
/* The one-way event word posted to every pixel window's events port after a theme switch. */
#define GUI_EVENT_THEME 0x0C000000u
/* A GuiOpenKit request: a resizable window on DESKTOP. The reply matches GUI_OPEN's. */
#define GUI_OPEN_KIT 13u
/* A GuiSurface request: the resizable window's image moves to a new shared range. */
#define GUI_SURFACE 14u
/* Posted to a resizable window when the desktop changes its body: height << 11 | width. */
#define GUI_EVENT_RESIZE 0x0B000000u
/* The largest body a desktop window has, the zoomed window under its 16 pixel title. */
#define GUI_KIT_W_MAX 1024
#define GUI_KIT_H_MAX 688

typedef struct GuiPatch {
    KSharedRange page;
    int32_t x, y, width, height;
} GuiPatch;

typedef struct GuiClipOffer {
    int32_t handle;
    uint32_t count;
    GuiClipFormat formats[GUI_CLIP_MAX];
} GuiClipOffer;

#define GUI_HEADER_BYTES 4u /* closed flag, followed by two complete images */

/* The GUI snapshots this record. Its handle also identifies the launcher until detach. */
typedef struct GuiConsoleLaunch {
    char path[128];
    char args[256];
} GuiConsoleLaunch;

typedef struct GuiOpenRequest {
    int32_t events;
    int32_t handle;
    int32_t width;
    int32_t height;
    char title[GUI_TITLE_BYTES];
} GuiOpenRequest;

/* GuiOpenRequest with the least body size added. The sizes are 16-bit so that the request keeps
 * the full title and still fits the 48 bytes of a message. */
typedef struct GuiOpenKit {
    int32_t events;
    int32_t handle;
    uint16_t width;
    uint16_t height;
    uint16_t min_w;
    uint16_t min_h;
    char title[GUI_TITLE_BYTES];
} GuiOpenKit;

/* The window's current handle, the fresh one holding two images of the new size, and the size. */
typedef struct GuiSurface {
    int32_t old_handle;
    int32_t new_handle;
    int32_t width;
    int32_t height;
} GuiSurface;

/* A task ID names a mailbox. Its non-reused port handle identifies this incarnation. */
static void gui_mailbox(char *name, uint32_t id)
{
    strcpy(name, "gui.input.00");
    name[10] = '0' + id / 10;
    name[11] = '0' + id % 10;
}

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
