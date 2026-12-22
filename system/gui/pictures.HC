/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The window pictures: a texture of each window's whole surface, on DESKTOP and in a tiled frame that
// draws lists (tile_gpu.HC). Twelve windows' pictures can want more VRAM than there is, so when one
// does not fit, others give theirs up, in this order: those of minimised windows and of frames not
// shown, those of windows covered whole and, only for a window already open, those of the visible
// windows below it. Nothing is given up while there is room.
//
// A window without its picture is starved. It shows a plain body, and its lists are skipped (DrawRun).
// It gets a picture again when it shows and the layout has changed or a texture has gone back
// (PicturesReturn), never each frame; one that draws with lists is then sent GUI_EVENT_EXPOSE. The
// window in front goes first, so one starved at the back cannot take from those above it. The bar
// says so once, when a window that shows is starved.
//
// Every other allocation the desktop makes is made at the start (ScreenReserve), so none of them can
// find that the windows have taken the VRAM.

static Bool pictures_starved; // some window is, shown or not
static Bool pictures_told;    // the bar has said so, since none that shows was last starved
static Bool pictures_room;    // a texture has gone back since PicturesReturn last looked

static I32 Reserve(I32 bytes, CoreResource *out)
{
    return core_alloc(display, CORE_VRAM, bytes, 0, out);
}

// At the start: the allocations the desktop uses later, whatever the theme. Returns 0, or the
// device's status.
static I32 ScreenReserve()
{
    I32 status;

    if ((status = Reserve(GUI_WIDTH * SKY_ROWS, &sky)) ||
        (status = Reserve(RAIL_WIDTH * SKY_ROWS, &rail_pixels)) ||
        (status = Reserve(sizeof(art_data), &art_pixels)) ||
        (status = Reserve(sizeof(packed_patch), &patch_buffer)) ||
        (status = Reserve(2 * MENU_NAME_BYTES, &name_pixels)) ||
        (status = Reserve(SYS_ICON_BYTES, &gear_pixels)) ||
        (status = Reserve(2 * SYS_ICON_BYTES, &plain_pixels))) {
        return status;
    }
    for (I32 i = 0; i < RING_POOL && !status; i++) {
        status = Reserve(RING_W * RING_ROWS, &ring_buffers[i]);
        if (!status) {
            status = Reserve(sizeof(text_map), &text_maps[i]);
        }
    }
    return status;
}

// Releases the texture *slot holds, if any, and empties it.
static U0 TextureRelease(CoreResource *slot)
{
    if (*slot && !failure) {
        failure = core_release(display, *slot);
        if (!failure) {
            *slot = 0;
            desk_textures--;
            pictures_room = true;
        }
    }
}

// Releases the textures of windows closed or resized, in any frame, before a frame allocates any.
static U0 TexturesRelease()
{
    // A list just submitted ahead of the frame pins the texture it drew into until it has run, and
    // CORE will not release a pinned one: a window closed or resized in the list's turn waits here.
    for (I32 i = 0; i < GUI_PANES_MAX && !failure; i++) {
        if (retired[i] || retired_start[i]) {
            ListWait();
            TextureRelease(&retired[i]);
            TextureRelease(&retired_start[i]);
        }
    }
}

// The pane whose picture goes first when one other than keep's needs room, or -1; *shows says whether
// part of it can be seen. Of the
// windows that show, only those lower in the stack than below can. The window being dragged is hidden
// only while the frame composes (DragCapture).
static I32 PictureSpare(class GuiState *g, class Pane *keep, I32 below, Bool *shows)
{
    *shows = false;
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->texture && p != keep && i != held_window && (p->hidden || p->frame != g->frame)) {
            return i;
        }
    }
    for (I32 pass = 0; pass < 2 && ON_DESK(g); pass++) {
        for (I32 z = 0; z < (pass ? below : stack_size); z++) {
            I32 slot = stack_order[z];
            class Pane *p = &g->panes[slot];
            if (p->texture && p != keep && slot != held_window &&
                (pass || !Repair(g, stack_size - 1, Bounds(p), z))) {
                *shows = pass != 0;
                return slot;
            }
        }
    }
    return -1;
}

// A window that shows has no picture: the bar says so, once until there is none (PicturesReturn).
static U0 PictureTell(class GuiState *g)
{
    if (!pictures_told) {
        CmdlineMessage(g, "No video memory for every window. Close or minimise one", "");
    }
    pictures_told = true;
}

// Releases the picture of pane slot, whose lists have all run; shows says part of the window can be
// seen. A client that drew it with lists draws the window again when it has one. Returns whether it
// went.
static Bool PictureDrop(class GuiState *g, I32 slot, Bool shows)
{
    if (slot < 0 || core_release(display, g->panes[slot].texture)) {
        return false;
    }
    class Pane *p = &g->panes[slot];
    p->texture = 0;
    p->image = 0;
    p->smooth_pairs = 0;
    p->draw_open = false;
    p->draw_late = false;
    memset(p->draw_held, 0, sizeof(p->draw_held));
    draw_hidden[slot] = draw_hidden[slot] || p->draw_gpu;
    p->draw_gpu = false;
    p->starved = g->frames[p->frame].desktop;
    pictures_starved = pictures_starved || p->starved;
    if (shows && p->starved) {
        // The screen still has the last picture, which would pass for what the window shows now.
        WindowDamage(g, p);
        PictureTell(g);
    }
    desk_textures--;
    "GUI picture %d dropped\n", slot;
    return true;
}

// Allocates a picture of bytes and leaves spare more free, in one piece. Returns 0, or the device's
// status with nothing allocated.
static I32 PictureAlloc(I32 bytes, I32 spare, CoreResource *out)
{
    CoreResource extra;
    I32 status = core_alloc(display, CORE_VRAM, bytes, 0, out);

    if (status || !spare) {
        return status;
    }
    status = core_alloc(display, CORE_VRAM, spare, 0, &extra);
    core_release(display, status ? *out : extra);
    return status;
}

// The largest picture a DESKTOP window has, or bytes. A window's first list needs a second texture
// for a frame (GpuFresh), without which it draws in software, up to seconds for a large window.
static I32 PictureLargest(class GuiState *g, I32 bytes)
{
    for (I32 z = 0; z < stack_size; z++) {
        class Pane *p = &g->panes[stack_order[z]];
        bytes = p->surface_w * p->surface_h > bytes ? p->surface_w * p->surface_h : bytes;
    }
    return bytes;
}

// Allocates a picture of bytes for pane keep, taking from others only when there is no room
// (PictureSpare). below is PICTURE_COPY for a list's second texture, or PICTURE_OPEN for a window
// about to open, with keep NULL: both take only from windows that do not show, and an open leaves
// room for a second texture. Otherwise it is keep's place in the stack, as for PictureSpare. Returns
// 0, or the device's status.
static I32 PictureTake(class GuiState *g, I32 bytes, class Pane *keep, I32 below, CoreResource *out)
{
    I32 spare = below == PICTURE_OPEN ? PictureLargest(g, bytes) : 0;
    I32 status = PictureAlloc(bytes, spare, out);
    Bool shows;

    if (status == AEVUM_DEVICE_NO_SPACE) {
        // Lists still to run pin the textures they draw into.
        GpuSettle();
        TexturesRelease();
        status = failure ? failure : PictureAlloc(bytes, spare, out);
    }
    while (status == AEVUM_DEVICE_NO_SPACE) {
        I32 slot = PictureSpare(g, keep, below, &shows);
        if (!PictureDrop(g, slot, shows)) {
            break;
        }
        status = PictureAlloc(bytes, spare, out);
    }
    desk_textures += !status;
    return status;
}

// The picture of a DESKTOP window about to open, w x h. False when there is no room even with those
// of the windows that do not show: the open is refused. While the screen is lent, or before it
// opens, the window opens without one and the next frame sees to it.
static Bool PictureOpen(class GuiState *g, I32 w, I32 h, CoreResource *out)
{
    I32 status = g->lent || g->reopen ? AEVUM_DEVICE_LOST : PictureTake(g, w * h, NULL, PICTURE_OPEN, out);

    if (status) {
        *out = 0;
    }
    return status != AEVUM_DEVICE_NO_SPACE;
}

// Gives the pane a texture of its whole surface, unless it has one, and its image a view of that,
// unless it has a live one. made says whether the view is new, so the texture is to be drawn again
// whole. below is as for PictureTake. Returns 0, or the device's status.
static I32 PaneTexture(class Pane *p, Bool *made, I32 below)
{
    I32 w = p->surface_w;
    I32 h = p->surface_h;
    CoreSurface info;
    CoreSurface s = {0, w, h, w, 8, CORE_VRAM, 0, 0};
    Bool fresh = !p->texture;
    I32 status;

    *made = false;
    if (fresh) {
        status = PictureTake(&gui, w * h, p, below, &p->texture);
        if (status) {
            p->texture = 0;
            return status;
        }
    }
    // A new texture's image is never an old view, which in a tiled frame views the staging allocation.
    if (!fresh && p->image && !core_view_info(display, p->image, &info)) {
        return 0;
    }
    *made = true;
    return core_view(display, p->texture, &s, &p->image);
}

// There is no room for the picture of p, which shows.
static U0 PictureStarve(class GuiState *g, class Pane *p)
{
    if (p->texture) {
        PictureDrop(g, p - g->panes, true);
    }
    p->starved = true;
    pictures_starved = true;
    PictureTell(g);
}

// Gives a new picture the GUI's copy, until a client that draws with lists has drawn the window again.
// Those lists run into this picture, which already has the copy, so they need no second texture as a
// window's first list does (GpuStart).
static U0 PictureFill(class GuiState *g, class Pane *p, I32 slot)
{
    if (!draw_hidden[slot]) {
        p->shared_dirty = true;
        return;
    }
    draw_hidden[slot] = false;
    ScreenUpload(p, 0, 0, p->surface_w, p->surface_h);
    p->shared_dirty = failure != 0;
    WindowDamage(g, p);
    DrawExpose(p);
    p->draw_gpu = !failure && !p->expose_pending;
}

// Before a frame draws: the starved windows that show get their pictures again, from the front, once
// something has changed that can have made room. Not while a window's snapshot is dragged.
static U0 PicturesReturn(class GuiState *g)
{
    Bool shown = false;
    Bool made;

    if (!pictures_starved || captured || failure ||
        !(pictures_room || glyph_damage.count || (g->dirty & GUI_DIRTY_DESKTOP))) {
        return;
    }
    pictures_room = false;
    pictures_starved = false;
    for (I32 z = stack_size - 1; z >= 0 && !failure; z--) {
        I32 slot = stack_order[z];
        class Pane *p = &g->panes[slot];
        if (!p->starved || p->hidden || !Repair(g, stack_size - 1, Bounds(p), z)) {
            pictures_starved = pictures_starved || p->starved;
            continue;
        }
        I32 status = PaneTexture(p, &made, z);
        if (status == AEVUM_DEVICE_NO_SPACE) {
            shown = true;
            PictureStarve(g, p);
            continue;
        }
        failure = status;
        p->starved = failure != 0;
        pictures_starved = pictures_starved || p->starved;
        if (!failure) {
            "GUI picture %d back\n", slot;
            PictureFill(g, p, slot);
        }
    }
    pictures_told = pictures_told && (shown || failure);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
