/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Room for a window picture (pictures.HC). When one does not fit, the programs' surfaces leave video
// memory (PixmapsYield). If that is not enough other windows give their pictures up, in this order:
// those of minimised windows and of frames not shown, those of windows covered whole and, only for a
// window already open, those of the visible windows below it, the lowest first. What must go is worked
// out before any does, by asking CORE whether the heap would then hold the new picture (core_fits):
// none goes when all of them would not make room, and none that is not needed.

#define PICTURE_COPY -1   // a picture takes only the room there is
#define PICTURE_UNSEEN -2 // it takes the pictures of windows that do not show as well

static Bool pictures_starved; // some window is, shown or not
static Bool pictures_told;    // the bar has said so, since none that shows was last starved
static Bool pictures_room;    // a texture has gone back since PicturesReturn last looked
static U32 pictures_tried;    // a bit for each slot PicturesReturn found no room for in this drag

// The windows that can give their pictures up, the first to go first.
class PictureOrder {
    I32 slot[GUI_PANES_MAX];
    CoreResource texture[GUI_PANES_MAX];
    Bool shows[GUI_PANES_MAX]; // part of it can be seen
    I32 count;
};

// Releases the textures of windows closed or resized, in any frame, before a frame allocates any.
static U0 TexturesRelease()
{
    if (pixmaps_gone) {
        PixmapsRelease();
        pictures_room = true;
    }
    // A list just submitted ahead of the frame pins the texture it drew into until it has run, and
    // CORE will not release a pinned one: a window closed or resized in the list's turn waits here.
    if (retired_count) {
        ListWait();
    }
    while (retired_count && !failure) {
        failure = core_release(display, retired[retired_count - 1]);
        if (!failure) {
            retired_count--;
            desk_textures--;
            pictures_room = true;
        }
    }
}

static U0 PictureOffer(class PictureOrder *o, I32 slot, Bool shows)
{
    o->slot[o->count] = slot;
    o->texture[o->count] = gui.panes[slot].texture;
    o->shows[o->count++] = shows;
}

// Lists into o the windows that can give their pictures up for keep's. Of those that show, only those
// lower in the stack than below can, and none while a window's snapshot is dragged: what it covers
// changes when it is let go. The window being dragged never does: it is hidden only while the frame
// composes (DragCapture).
static U0 PictureOffers(class GuiState *g, class Pane *keep, I32 below, class PictureOrder *o)
{
    o->count = 0;
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->texture && p != keep && i != held_window && (p->hidden || p->frame != g->frame)) {
            PictureOffer(o, i, false);
        }
    }
    for (I32 pass = 0; pass < (captured ? 1 : 2) && ON_DESK(g); pass++) {
        Bool shows = pass != 0;
        for (I32 z = 0; z < (shows ? below : stack_size); z++) {
            I32 slot = stack_order[z];
            class Pane *p = &g->panes[slot];
            if (!p->hidden && p->texture && p != keep && slot != held_window &&
                shows == (Repair(g, stack_size - 1, Bounds(p), z) != 0)) {
                PictureOffer(o, slot, shows);
            }
        }
    }
}

static U0 PictureKeep(class PictureOrder *o, I32 i)
{
    o->count--;
    for (; i < o->count; i++) {
        o->slot[i] = o->slot[i + 1];
        o->texture[i] = o->texture[i + 1];
        o->shows[i] = o->shows[i + 1];
    }
}

// Leaves in o only the windows whose pictures must go for one of bytes. False when all of them would
// not make room.
static Bool PictureChoose(class PictureOrder *o, I32 bytes)
{
    I32 need = 0;

    if (core_fits(display, bytes, o->texture, o->count)) {
        return false;
    }
    while (core_fits(display, bytes, o->texture, need)) {
        need++;
    }
    o->count = need;
    // The room can lie beside the last ones alone: those before it that do not help stay.
    for (I32 i = need - 2; i >= 0; i--) {
        class PictureOrder fewer = *o;
        PictureKeep(&fewer, i);
        if (!core_fits(display, bytes, fewer.texture, fewer.count)) {
            *o = fewer;
        }
    }
    return true;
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
    class Pane *p = &g->panes[slot];

    if (core_release(display, p->texture)) {
        return false;
    }
    p->texture = 0;
    p->image = 0;
    p->smooth_pairs = 0;
    p->draw_open = false;
    p->draw_late = false;
    memset(p->draw_held, 0, sizeof(p->draw_held));
    draw_hidden[slot] = draw_hidden[slot] || p->copy_stale;
    p->draw_gpu = false;
    p->starved = g->frames[p->frame].desktop || p->drawable;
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

// Allocates a picture of bytes for pane keep, taking from others only when there is no room. below is
// PICTURE_COPY to take none, PICTURE_UNSEEN to take only from windows that do not show, or else keep's
// place in the stack (PictureOffers). Returns 0, or the device's status.
static I32 PictureTake(class GuiState *g, I32 bytes, class Pane *keep, I32 below, CoreResource *out)
{
    I32 status = core_alloc(display, CORE_VRAM, bytes, 0, out);
    class PictureOrder o;

    if (status == AEVUM_DEVICE_NO_SPACE && below != PICTURE_COPY) {
        // Lists still to run pin the textures they draw into.
        GpuSettle();
        TexturesRelease();
        PixmapsYield();
        PictureOffers(g, keep, below, &o);
        if (!failure && PictureChoose(&o, bytes)) {
            for (I32 i = 0; i < o.count; i++) {
                // One still in use goes another time: PicturesReturn looks again.
                pictures_room = !PictureDrop(g, o.slot[i], o.shows[i]) || pictures_room;
            }
        }
        status = failure ? failure : core_alloc(display, CORE_VRAM, bytes, 0, out);
    }
    desk_textures += !status;
    return status;
}

// The picture of a DESKTOP window about to open, w x h. False when there is no room even with those
// of the windows that do not show: the open is refused, and they keep theirs. While the screen is
// lent, or before it opens, the window opens without one and the next frame sees to it.
static Bool PictureOpen(class GuiState *g, I32 w, I32 h, CoreResource *out)
{
    I32 status = g->lent || g->reopen ? AEVUM_DEVICE_LOST : PictureTake(g, w * h, NULL, PICTURE_UNSEEN, out);

    if (status) {
        *out = 0;
    }
    return status != AEVUM_DEVICE_NO_SPACE;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
