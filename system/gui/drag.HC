/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Keep the underlying glyph cells intact, including colours and transparency.
static CoreRect original, target, shown;
static Bool live_move, live_size, visible;
static U32 tag_row[GUI_COLUMNS]; // the cells under the object tag (folders.HC), which shown places

static U0 DragBegin(class Pane *p, I32 slot, Bool resize, I32 x, I32 y)
{
    // Raise an obscured pane and publish it before capturing its pixels.
    drag_ready = false;
    original.x = p->x;
    original.y = p->y;
    original.w = p->w;
    original.h = p->h;
    target = original;
    held_window = slot;
    sizing = resize;
    offset_x = x - (resize ? p->w : p->x);
    offset_y = y - (resize ? p->h : p->y);
}

static U0 DragRestore(Bool reset)
{
    if (visible && !reset) {
        ScreenCells(shown.x, shown.y, tag_row, shown.w);
    }
    visible = false;
}

static U0 DragApply(class GuiState *g)
{
    class Pane *p = &g->panes[held_window];
    if (p->x != target.x || p->y != target.y || p->w != target.w || p->h != target.h) {
        DeskMove(p, held_window, target.x, target.y, target.w, target.h);
    }
}

static Bool DragEscape(class GuiState *g, U32 event)
{
    if (held_window < 0 && held_object < 0) {
        return false;
    }
    if (event != ((ROUTE_KEY << 24) | ROUTE_PRESSED | 41) && event != ((ROUTE_CHAR << 24) | 27)) {
        return false;
    }
    if (held_window >= 0) {
        target = original;
        DragApply(g);
    }
    DeskCancel();
    swallow = true;
    g->dirty |= GUI_DIRTY_CMDLINE;
    return true;
}

// Snap once per input batch. Moving a window keeps the console ring intact.
static U0 DeskDrag(class GuiState *g)
{
    if (held_window < 0) {
        return;
    }
    class Pane *p = &g->panes[held_window];
    I32 x = (g->pointer_x - offset_x + 4) & ~7;
    I32 y = (g->pointer_y - offset_y + 8) & ~15;
    I32 w = p->w;
    I32 h = p->h;
    if (sizing) {
        w = DeskClamp(x, SurfaceLeastW(p), GUI_WIDTH - p->x);
        h = DeskClamp(y, SurfaceLeastH(p), DESK_BOTTOM - p->y);
        x = p->x;
        y = p->y;
    } else {
        x = DeskClamp(x, 0, GUI_WIDTH - w);
        y = DeskClamp(y, GUI_CELL_H, DESK_BOTTOM - h);
    }

    target.x = x;
    target.y = y;
    target.w = w;
    target.h = h;
    if (sizing ? live_size : live_move) {
        DragApply(g);
    } else {
        preview = x != p->x || y != p->y || w != p->w || h != p->h;
    }
}

static U0 DragEnd(class GuiState *g)
{
    if (held_window >= 0) {
        DeskDrag(g);
        if (preview) {
            DragApply(g);
        }
        if (sizing) {
            SurfaceResized(&g->panes[held_window]);
        }
    }
}

// Tiled panes and floating windows never render at the same time. Reuse
// the tiled workspace as a single window-sized snapshot, including text,
// decoration and client pixels. The cursor is only on the output page.
static CoreView snapshot;
static Bool pointer_seen;

static U0 DragCapture(class GuiState *g)
{
    if (held_window < 0 || sizing || live_move || !drag_ready || (!preview && !captured)) {
        return;
    }
    class Pane *p = &g->panes[held_window];
    if (!captured) {
        CoreSurface s = {0, GUI_WIDTH, GUI_HEIGHT, GUI_WIDTH, 8, CORE_VRAM, 0, 0};
        CoreSurface info;
        if ((!snapshot || core_view_info(display, snapshot, &info)) &&
            core_view(display, pixels, &s, &snapshot)) {
            return;
        }
        drag_source = Bounds(p);
        if (ScreenDraft()) {
            if (!read_snap) {
                failure = SourcePP(pixels, GUI_HEIGHT, &snap_view, &read_snap);
            }
            CoreRect dst = {0, 0, drag_source.w, drag_source.h};
            CopyRegion(snapshot, dst, read_done, drag_source.x, drag_source.y);
        }
        if (failure) {
            return;
        }
        captured = true;
        LayoutDamage(drag_source);
    }
    // Exclude the pane during composition only. Input, IPC and the task
    // strip see its normal state. Repair the old bounds once per page.
    p->hidden = true;
}

// Restore the model even when submission failed. A missing first
// snapshot must be taken again from a successfully published frame.
static U0 DragPublished(class GuiState *g, Bool was_captured)
{
    if (captured) {
        g->panes[held_window].hidden = false;
        if (!was_captured && !g->presented) {
            captured = false;
            drag_ready = false;
        }
    }
    if (held_window >= 0 && !drag_ready && g->presented) {
        drag_ready = true;
        compact_present = preview;
    }
}

static U0 DragStroke(I32 x, I32 y, I32 w, I32 h)
{
    CoreRect r = {x, y, w, h};
    if (!failure) {
        failure = draw_fill(&draft, raster_page, r, 80, 0);
    }
}

// Each physical page carries its own previous pointer and window.
// A moving snapshot overwrites the intersection. Only restore the
// exposed strips from the clean composite, including on reversal.
static CoreRect trail[2], pointer_area[2];

static CoreRect ShadowBounds(CoreRect rect);
static Bool ShadowTouches(CoreRect rect);

static U0 RestoreOverlay()
{
    CoreRect old = trail[output_page];
    CoreRect cursor = pointer_area[output_page];
    CoreRect hit;
    if (old.w && captured && Intersect(old, ShadowBounds(target), &hit)) {
        CoreRect strips[4];
        I32 count = Outside(old, hit, strips);
        for (I32 i = 0; i < count; i++) {
            CoreRect r = strips[i];
            CopyRegion(raster_page, r, read_done, r.x, r.y);
        }
    } else {
        CopyRegion(raster_page, old, read_done, old.x, old.y);
    }
    // The new snapshot overwrites a pointer inside its body.
    if (captured && cursor.x >= target.x && cursor.y >= target.y &&
        cursor.x + cursor.w <= target.x + target.w && cursor.y + cursor.h <= target.y + target.h) {
        cursor.w = 0;
    }
    if (!failure && cursor.w && ShadowTouches(cursor)) {
        CopyRegion(raster_page, cursor, read_done, cursor.x, cursor.y);
    } else if (!failure && cursor.w) {
        failure = draw_copy(&draft, raster_page, cursor.x, cursor.y, composite, cursor, 0);
    }
    trail[output_page].w = 0;
    pointer_area[output_page].w = 0;
}

static I32 DeskCursor(class GuiState *g);

static U0 DesktopOverlay()
{
    if (captured) {
        CoreRect area = ShadowBounds(target);
        CopyRegion(raster_page, area, read_snap, 0, 0);
        trail[output_page] = area;
    } else if (preview && held_window >= 0 && (sizing || drag_ready)) {
        trail[output_page] = target;
        DragStroke(target.x, target.y, target.w, 2);
        DragStroke(target.x, target.y + target.h - 2, target.w, 2);
        DragStroke(target.x, target.y, 2, target.h);
        DragStroke(target.x + target.w - 2, target.y, 2, target.h);
    }
    if (!failure && pointer_seen && art && gui.pointer_y < GUI_HEIGHT) {
        CoreRect area = {gui.pointer_x, gui.pointer_y, 16, 19};
        area.w = DeskClamp(GUI_WIDTH - area.x, 0, area.w);
        area.h = DeskClamp(GUI_HEIGHT - area.y, 0, area.h);
        pointer_area[output_page] = area;
        CoreRect cursor = {DeskCursor(&gui), 32, 16, 19};
        failure = draw_key(&draft, raster_page, gui.pointer_x, gui.pointer_y, art, cursor, 0, 0);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
