/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Draw lists in tiled frames (ADR 0069). A shared pane of the shown tiled frame that draws lists has
// a texture of its whole surface, as a desktop window has, and its image views that texture, not the
// staging allocation (staging.HC). Its lists run into the texture on the GPU path (draw_gpu.HC), and
// the frame copies the pane's damage from there to the draw page (ScreenCopy). A drawable has one from
// the start. Text and pixel panes, and other shared panes that send no lists, keep the staging path. A
// pane keeps its texture while another frame is shown; closing it or a new size retires the texture, as
// for a desktop window.

// Gives the pane its texture, drawn whole the first time and after a loan (PictureFill). A texture the
// device has no room for leaves the pane on the software path, which needs none. A drawable has no such
// path: it is starved, as a DESKTOP window is, and shows its plain body until there is room.
static U0 TileTexture(class GuiState *g, class Pane *p)
{
    Bool made;
    I32 status = PaneTexture(p, &made, PICTURE_UNSEEN);

    if (status == AEVUM_DEVICE_NO_SPACE && p->drawable) {
        PictureStarve(g, p);
        p->pages = GUI_RASTER_PAGES;
        return;
    }
    if (status) {
        if (p->texture) {
            failure = status;
        }
        return;
    }
    if (p->starved) {
        p->starved = false;
        draw_hidden[p - g->panes] = false;
        "GUI picture %d back\n", p - g->panes;
    }
    if (made) {
        PictureFill(p);
        p->pages = GUI_RASTER_PAGES;
    }
}

// Starts a tiled frame: false while it is held for a step still open on the GPU path, as DESKTOP is
// (DrawHold). Otherwise the retired textures are released, then each pane of the frame that draws
// lists gets its texture. A starved one asks again only once something may have made room.
static Bool TileBegin(class GuiState *g)
{
    if (DrawHold(g)) {
        g->presented = false;
        return false;
    }
    TexturesRelease();
    Bool room = pictures_room || (g->dirty & GUI_DIRTY_DESKTOP) != 0;
    Bool short_of = false;
    for (I32 i = 0; i < GUI_PANES_MAX && !failure; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED && p->frame == g->frame && (!p->starved || room) &&
            (p->drawable || (p->surface && p->draw_handle))) {
            TileTexture(g, p);
        }
        short_of = short_of || (p->used && p->starved && p->frame == g->frame);
    }
    pictures_room = false;
    pictures_told = pictures_told && short_of;
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
