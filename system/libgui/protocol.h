/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_GUI_PROTOCOL_H
#define AEVUM_GUI_PROTOCOL_H

#include <aevum_gui.h>
#include <string.h>

#define GUI_SERVICE "gui.v1"
/* The task name of /BIN/TERM's watcher thread (system/term/wait.c), which the desktop does not take
 * for TERM's program (system/gui/task_tree.HC). */
#define GUI_TERM_WATCHER "TERMWAKE"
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
 * 32-bit stamp, which changes at each theme switch, then GUI_THEME_TEXT bytes: the console colour
 * map, attribute colour i to its palette index. A client that reads only the first
 * GUI_THEME_REPLY_BYTES bytes sees the older reply. */
#define GUI_THEME_GET 12u
#define GUI_THEME_ROLES 16u
#define GUI_THEME_REPLY_BYTES (GUI_THEME_ROLES + 4u)
#define GUI_THEME_TEXT 16u
#define GUI_THEME_REPLY_TEXT_BYTES (GUI_THEME_REPLY_BYTES + GUI_THEME_TEXT)
/* The one-way event word posted to every pixel window's events port after a theme switch. */
#define GUI_EVENT_THEME 0x0C000000u
/* A GuiOpenKit request: a resizable window on DESKTOP. The reply matches GUI_OPEN's. */
#define GUI_OPEN_KIT 13u
/* A GuiImages request: the resizable window's image moves to a new shared range. For a window without
 * images (GUI_OPEN_DRAWABLE) a new_handle of 0 gives it a new size, and a range gives it images. */
#define GUI_IMAGES 14u
/* Posted to a resizable window when the desktop changes its body: height << 11 | width. */
#define GUI_EVENT_RESIZE 0x0B000000u
/* The largest body a resizable window has: a tile the height of a V2 tiled frame, which reaches the
 * foot of the screen, under its 16 pixel title: V2's limit. A V2 desktop window stops above the
 * taskbar on the screen's last row, at a body of 1024 x 720, and the obsolete emulator_2 one at
 * 1024 x 688; a window opened taller is told that body at once with GUI_EVENT_RESIZE. */
#define GUI_KIT_W_MAX 1024
#define GUI_KIT_H_MAX 736
/* A GuiMenuSet request: the window's menu tree, read from a shared range, replaces the last one. */
#define GUI_MENU_SET 15u
/* Posted to a window when the user chooses one of its menu items: the item's 24-bit command. */
#define GUI_EVENT_MENU 0x0A000000u
/* Posted to a resizable window when the user presses its close box: the window stays open until
 * its client closes it, unless the client is gone or does not answer (spec/abi/libgui-v1.md). */
#define GUI_EVENT_CLOSE 0x0D000000u
/* Posted to a pixel window when it gains (bit 0 set) or loses the keyboard. */
#define GUI_EVENT_FOCUS 0x0E000000u
#define GUI_MENU_MAX 128
#define GUI_MENU_LABEL 24
#define GUI_MENU_KEY 12
#define GUI_MENU_DISABLED 1u
#define GUI_MENU_CHECKED 2u
#define GUI_MENU_SEPARATOR 4u
#define GUI_MENU_APP 8u /* the first record may name the application, shown in bold */

/* One record of a menu tree. Depth 0 is a menu title, in which & marks the Alt letter, and depth 1
 * an item of the title before it. key labels the item's shortcut; key_label is 0 in v1. */
typedef struct {
    uint8_t depth;
    uint8_t flags;
    uint16_t key_label;
    int32_t command;
    char label[GUI_MENU_LABEL];
    char key[GUI_MENU_KEY];
} GuiMenuItem;

/* The window's current handle, and a range holding a uint32_t count then count GuiMenuItems. */
typedef struct {
    int32_t window;
    KSharedRange tree;
} GuiMenuSet;

/* A KSharedRange of exactly GUI_CLASS_MAX GuiClass records, which the desktop fills with the object
 * classes it knows and zeroes after them. The reply's type is the count filled. */
#define GUI_CLASSES 16u
#define GUI_CLASS_MAX 32
#define GUI_CLASS_NAME 16
#define GUI_CLASS_IN_APP 1u /* the class's code is linked into each application (LIBKIT) */

/* One class: its zero-terminated name, its object table version and where its code runs. */
typedef struct {
    char name[GUI_CLASS_NAME];
    uint32_t version;
    uint32_t where;
} GuiClass;

/* A GuiDraw request: run a list of drawlist commands (system/drawlist/drawlist.h) into the window's
 * image. list is a range of the window's command allocation, GUI_DRAW_BYTES made on first use. */
#define GUI_DRAW 17u
#define GUI_DRAW_BYTES 16384u
/* Set on every list of a step but the last: the desktop shows the step only after the last list. */
#define GUI_DRAW_CONTINUES 1u
/* Posted to a window that has sent a draw list when the desktop loses its image: redraw it all. */
#define GUI_EVENT_EXPOSE 0x0F000000u

/* No payload. The reply carries a GuiStatus. A desktop without this request replies KERR_INVALID;
 * later desktops may add words, so a client reads the ones it knows. */
#define GUI_STATUS_GET 18u

/* What only the desktop knows: the frames it composed and showed in the last whole second, rounded
 * to frames a second, 0 when nothing changed; and the screen's size in pixels. */
typedef struct GuiStatus {
    uint32_t frame_rate;
    uint32_t width;
    uint32_t height;
} GuiStatus;

/* The window's current handle and the byte offset of its writable image, as present rectangle
 * passes, then the list's range and the flags. */
typedef struct GuiDraw {
    int32_t window;
    uint32_t page;
    KSharedRange list;
    uint32_t flags;
} GuiDraw;

/* Surfaces: images the desktop holds for a window, which its draw lists name (DL_SURFACE) and which
 * go with the window. Types 19 to 21 are kept for the class registry's next version.
 *
 * GUI_SURFACE_LOAD carries a GuiSurfaceLoad. The desktop copies the pixels before it replies, so the
 * client may then free them. The reply's type is the surface's handle, above 0, or a negative KERR. */
#define GUI_SURFACE_LOAD 22u
/* A GuiSurfaceFree: the handle then draws nothing. */
#define GUI_SURFACE_FREE 23u
/* A uint32_t, one of GUI_STOCK_*: the reply carries a GuiSurfaceInfo of a surface the desktop shares
 * with every window. It is never freed. */
#define GUI_SURFACE_STOCK 24u

/* A GuiOpenKit request, answered as GUI_OPEN_KIT's: a resizable window without images, which its program
 * draws with lists alone and the desktop keeps only in video memory. handle names one range of
 * GUI_DRAWABLE_BYTES, the closed flag and, at GUI_DRAWABLE_LIST, the command allocation, for the
 * window's life. A GuiDraw then has page 0, and PIXELS and KEYED are refused. */
#define GUI_OPEN_DRAWABLE 25u
#define GUI_DRAWABLE_LIST 4096u
#define GUI_DRAWABLE_BYTES (GUI_DRAWABLE_LIST + GUI_DRAW_BYTES)

/* The kinds of surface. A pixmap is an image of palette indices, loaded once. */
#define GUI_KIND_PIXMAP 1u
#define GUI_SURFACE_SIDE 1024          /* the widest and highest */
#define GUI_SURFACES 8                 /* the most a window has at a time */
#define GUI_SURFACE_BYTES (1024u * 1024u) /* and the most their rows take, each in whole words */

/* The window's current handle, and a range of exactly height rows of width bytes, each row filled up
 * to a multiple of 4. */
typedef struct GuiSurfaceLoad {
    int32_t window;
    uint32_t kind;
    KSharedRange pixels;
    int32_t width, height;
} GuiSurfaceLoad;

typedef struct GuiSurfaceFree {
    int32_t window;
    int32_t surface;
} GuiSurfaceFree;

typedef struct GuiPatch {
    KSharedRange page;
    int32_t x, y, width, height;
} GuiPatch;

typedef struct GuiPatchPair {
    KSharedRange page;
    int32_t rects[8];
} GuiPatchPair;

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

/* The window's current handle, the fresh one holding two images of the new size, or 0, and the size. */
typedef struct GuiImages {
    int32_t old_handle;
    int32_t new_handle;
    int32_t width;
    int32_t height;
} GuiImages;

/* ask.c: MsgSend, trying again for about a second while the desktop's queue is full. */
#define GUI_ASK_TRIES 100
int32_t gui_ask(int32_t service, KMessage *msg);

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
