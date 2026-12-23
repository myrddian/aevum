/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// The window pictures: a texture of each window's whole surface, on DESKTOP and in a tiled frame that
// draws lists (tile_gpu.HC). Twelve windows' pictures can want more VRAM than there is, so one that
// does not fit takes others' (picture_room.HC).
//
// A DESKTOP window without its picture is starved. It shows a plain body, and its lists are skipped
// (DrawRun). It gets a picture again when it shows and the layout has changed or a texture has gone
// back (PicturesReturn), never each frame; one that draws with lists is then sent GUI_EVENT_EXPOSE and
// keeps the plain body until it draws. The window in front goes first, so one starved at the back
// cannot take from those above it. The bar says so once, when a window that shows is starved.
//
// Every other allocation the desktop makes is made at the start (ScreenReserve), so none of them can
// find that the windows have taken the VRAM.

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
        (status = Reserve(SYS_ICON_BYTES, &gear_pixels)) || (status = Reserve(STOCK_BYTES, &pixmap_vram[0])) ||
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

// Gives the pane a texture of its whole surface, unless it has one, and its image a view of that,
// unless it has a live one. made says whether the view is new, so the texture is to be drawn again
// whole (PictureFill). below is as for PictureTake. Returns 0, or the device's status.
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

// Draws a new picture whole: the GUI's copy or, when lists have run that the copy does not have, the
// theme's plain body, which shows until the client has drawn the window again. The client is asked to
// here, so that no window is left plain. Lists it has sent since a loan may have been skipped (ViewLost)
// or run into the copy, which only a present makes known to be whole again.
static U0 PictureFill(class Pane *p)
{
    CoreRect whole = {0, 0, p->surface_w, p->surface_h};

    p->smooth_pairs = 0;
    if (!p->copy_stale) {
        ScreenUpload(p, 0, 0, whole.w, whole.h);
    } else if (ScreenDraft()) {
        failure = draw_fill(&draft, p->image, whole, gui.theme.body, 0);
        // One that has sent no list since it opened or changed size is about to (DrawableRun).
        if (p->drawn) {
            DrawExpose(p);
        }
    }
    // Nothing is owed: an upload to a texture the draft has just filled would be refused.
    p->shared_dirty = failure != 0;
    memset(p->patch, 0, sizeof(p->patch));
    p->patch_part_count = 0;
}

// There is no room for the picture of p, which shows. While a window's snapshot is dragged nothing is
// said: letting it go looks again, with the visible windows' pictures to take.
static U0 PictureStarve(class GuiState *g, class Pane *p)
{
    if (p->texture) {
        PictureDrop(g, p - g->panes, false); // it has no view
    }
    p->starved = true;
    pictures_starved = true;
    if (!captured) {
        PictureTell(g);
    }
}

// Before a frame draws: the starved windows that show get their pictures again, from the front, once
// something has changed that can have made room. While a window's snapshot is dragged each is tried once,
// and again only when a texture has gone back: the steps of the drag make no room.
static U0 PicturesReturn(class GuiState *g)
{
    Bool shown = false;
    Bool made;

    if (!pictures_starved || failure ||
        !(pictures_room || glyph_damage.count || (g->dirty & GUI_DIRTY_DESKTOP))) {
        return;
    }
    if (pictures_room || !captured) {
        pictures_tried = 0;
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
        if (pictures_tried & (1u << slot)) {
            shown = true;
            pictures_starved = true;
            continue;
        }
        I32 status = PaneTexture(p, &made, z);
        if (status == AEVUM_DEVICE_NO_SPACE) {
            shown = true;
            pictures_tried |= 1u << slot;
            PictureStarve(g, p);
            continue;
        }
        failure = status;
        p->starved = failure != 0;
        pictures_starved = pictures_starved || p->starved;
        if (!failure) {
            "GUI picture %d back\n", slot;
            draw_hidden[slot] = false;
            // DeskUpload draws it whole in this frame.
            p->shared_dirty = true;
            WindowDamage(g, p);
        }
    }
    pictures_told = pictures_told && (shown || failure);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
