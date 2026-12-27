/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#ifndef AEVUM_GUI_H
#define AEVUM_GUI_H

#include <kernel.h>

/* LIBGUI v1. One pixel window per task. Initialise to zero and close before reuse.
 * The session owns the palette. Images contain one palette index per pixel. */
#define GUI_TITLE_BYTES 32

typedef struct GuiWindow {
    int32_t width;
    int32_t height;
    /* Private to LIBGUI. */
    int32_t service;
    int32_t events;
    int32_t handle;
    uint32_t server;
    uint8_t *base;
    uint32_t offset;
    int32_t draw;       /* the command allocation, made by the first gui_draw */
    uint8_t *draw_base;
} GuiWindow;

int32_t gui_open(GuiWindow *window, const char *title, int32_t width, int32_t height);
/* The writable page has width bytes per row. Reacquire after a successful present. NULL once the window
 * has closed, and for one opened with gui_open_drawable. */
uint8_t *gui_pixels(GuiWindow *window);
int32_t gui_present(GuiWindow *window);
/* Copy this part of the writable page to the front. The writable page stays put. */
int32_t gui_present_rect(GuiWindow *window, int32_t x, int32_t y, int32_t width, int32_t height);
/* Two disjoint updates in one handoff, two consecutive x, y, width, height tuples. */
int32_t gui_present_pair(GuiWindow *window, const int32_t *rects);
/* Returns 1 for an event, 0 for empty, or a negative KERR, including KERR_NOT_FOUND
 * when the session or window closed. Motion coordinates are local to the pane body. */
int32_t gui_poll(GuiWindow *window, uint32_t *event);
/* As gui_poll; with wait it blocks until a message arrives. An empty post from any task but the GUI,
 * such as the wake gui_wake sends from another thread of the program, returns 0. */
int32_t gui_receive(GuiWindow *window, uint32_t *event, bool wait);
/* Posts that wake to the window's port, from another thread of the program that owns it. */
int32_t gui_wake(GuiWindow *window);
int32_t gui_close(GuiWindow *window);

/* A resizable window on DESKTOP, which the GUI shows first if MAIN is showing. The body is at
 * most 1024 x 736 (GUI_KIT_H_MAX, a V2 tile's limit; a desktop window, above the taskbar, is at
 * most 1024 x 720, and one opened taller is told that at once) and at least min_w x min_h. When
 * the body changes the window gets the event 0x0B000000 | height << 11 | width; gui_resize then
 * gives it an image of that size. */
int32_t gui_open_kit(GuiWindow *window, const char *title, int32_t width, int32_t height, int32_t min_w,
                     int32_t min_h);
/* As gui_open_kit, for a window its program draws with gui_draw alone. The desktop keeps its image in
 * video memory only and shares no copy, so gui_pixels is NULL, the presents fail with KERR_INVALID and
 * so do lists with PIXELS or KEYED. It shows the theme's body colour until its first list, and after
 * each resize until the next. A desktop that cannot do this answers KERR_INVALID: use gui_open_kit. */
int32_t gui_open_drawable(GuiWindow *window, const char *title, int32_t width, int32_t height, int32_t min_w,
                          int32_t min_h);
/* Gives such a window two blank images of its size. It is then as gui_open_kit leaves one. */
int32_t gui_use_pixels(GuiWindow *window);
/* Whether the window is open and the desktop has not closed it. */
bool gui_alive(const GuiWindow *window);
/* Replaces the images with blank ones of the new size. Reacquire gui_pixels afterwards. */
int32_t gui_resize(GuiWindow *window, int32_t width, int32_t height);

/* Runs count words of drawlist commands (system/drawlist/drawlist.h) into the window's image. PIXELS
 * and KEYED read the writable page. count is 0 to 4096. Set continues on every list of a step but
 * the last: the GUI shows the step after the last. Returns 0, or KERR_INVALID for a malformed list. */
int32_t gui_draw(GuiWindow *window, const uint32_t *words, int32_t count, bool continues);

/* Surfaces: images the GUI holds in video memory for the window. A draw list copies from one by its
 * handle (DL_SURFACE). gui_surface_load gives the GUI width x height palette indices, stride bytes from
 * one row to the next, and returns the handle, above 0, or a negative KERR: KERR_NO_SPACE when the
 * window has 8 or they hold 1 MiB. The program may then free its own copy. gui_surface_file loads them
 * from path at a byte offset, rows of width bytes, a multiple of 4. A surface lasts until it is freed
 * or its window closes. Sides are 1 to 1024. */
int32_t gui_surface_load(GuiWindow *window, const uint8_t *pixels, int32_t stride, int32_t width, int32_t height);
int32_t gui_surface_file(GuiWindow *window, const char *path, uint32_t offset, int32_t width, int32_t height);
int32_t gui_surface_free(GuiWindow *window, int32_t surface);

/* The surfaces the GUI shares with every window, which need no loading. GUI_STOCK_ICONS holds count
 * toolbar icons in rows of 16 x 16 (spec/abi/libgui-v1.md): icon i at (0, 16 i), and at (16, 16 i) as
 * it looks disabled in the current theme. key is the index to leave out. */
#define GUI_STOCK_ICONS 0u
/* The pictures the desktop shows its objects with, count of them side by side, each 56 x 48 with picture
 * i at (56 i, 0), in the current theme. The names are DESKTOP_ICON_NAMES (system/gui/desktop_protocol.h).
 * A desktop without objects has none: KERR_NOT_FOUND. */
#define GUI_STOCK_OBJECTS 1u

typedef struct GuiSurfaceInfo {
    int32_t surface;
    int32_t width, height;
    uint32_t key;
    uint32_t count;
} GuiSurfaceInfo;

int32_t gui_surface_stock(GuiWindow *window, uint32_t which, GuiSurfaceInfo *info);

/* Launch a normal GUI-owned text pane. A NULL path starts the shell, a NULL out
 * leaves all control with the desktop. The pane survives the launcher's exit.
 * The console and task IDs are snapshots. Initialise to zero before opening.
 * Close or detach before reuse. Detach leaves the pane running. */
typedef struct GuiConsole {
    int32_t console;
    int32_t task;
    int32_t control;
    int32_t service;
} GuiConsole;

int32_t gui_console_open(GuiConsole *out, const char *path, const char *args);
int32_t gui_console_focus(const GuiConsole *pane);
int32_t gui_console_close(GuiConsole *pane);
int32_t gui_console_detach(GuiConsole *pane);

/* One clipboard item can offer several representations of the same content.
 * Tags are nonzero four-byte identifiers. A text payload excludes the final NUL. */
#define GUI_CLIP_MAX 4u
#define GUI_CLIP_TEXT 0x54455854u
#define GUI_CLIP_PXL8 0x50584c38u

typedef struct GuiClipPart {
    uint32_t type;
    uint32_t size;
    const void *data;
} GuiClipPart;

typedef struct GuiClipFormat {
    uint32_t type;
    uint32_t size;
} GuiClipFormat;

int32_t gui_clip_copy(const GuiClipPart *parts, uint32_t count);
int32_t gui_clip_list(GuiClipFormat *formats, uint32_t capacity);
/* Returns the byte count. Pass NULL for a size query. No partial copies. */
int32_t gui_clip_read(uint32_t type, void *dst, uint32_t capacity);
/* Copies the first min(size, capacity) bytes and returns that count; dst may be NULL only for 0. */
int32_t gui_clip_read_head(uint32_t type, void *dst, uint32_t capacity);
int32_t gui_clip_clear(void);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
