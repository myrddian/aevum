/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Draw lists in tiled frames (ADR 0069). A shared pane of the shown tiled frame that draws lists has
// a texture of its whole surface, as a desktop window has, and its image views that texture, not the
// staging allocation (staging.HC). Its lists run into the texture on the GPU path (draw_gpu.HC), and
// the frame copies the pane's damage from there to the draw page (ScreenCopy). Text and pixel panes,
// and shared panes that send no lists, keep the staging path. A pane keeps its texture while another
// frame is shown; closing it or a new size retires the texture, as for a desktop window.

// Gives the pane its texture, drawn the first time from the GUI's copy of the whole surface. A
// texture the device has no room for leaves the pane on the software path, which needs none.
static U0 TileTexture(class Pane *p)
{
    Bool made;
    I32 status = PaneTexture(p, &made, PICTURE_COPY);

    if (status) {
        if (p->texture) {
            failure = status;
        }
        return;
    }
    if (made) {
        // The texture's pixels were lost: a client drawing on the GPU draws its window again.
        if (p->draw_gpu) {
            DrawExpose(p);
        }
        ScreenUpload(p, 0, 0, p->surface_w, p->surface_h);
        p->pages = GUI_RASTER_PAGES;
    }
}

// Starts a tiled frame: false while it is held for a step still open on the GPU path, as DESKTOP is
// (DrawHold). Otherwise the retired textures are released, then each pane of the frame that draws
// lists gets its texture.
static Bool TileBegin(class GuiState *g)
{
    if (DrawHold(g)) {
        g->presented = false;
        return false;
    }
    TexturesRelease();
    for (I32 i = 0; i < GUI_PANES_MAX && !failure; i++) {
        class Pane *p = &g->panes[i];
        if (p->used && p->kind == PANE_SHARED && p->frame == g->frame && p->surface && p->draw_handle) {
            TileTexture(p);
        }
    }
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
