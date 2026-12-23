/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Keep the underlying glyph cells intact, including colours and transparency.
// The map is readable. All changes still go through the owned CORE context.
static CoreRect original, target, shown;
static Bool live_move, live_size, visible;
static I32 live_console = -1;
static U32 west[GUI_ROWS], east[GUI_ROWS];
// The rows under the outline's top and bottom edges. The kernel reads a run of the map at once only
// into a single page (capture, kernel/protected/vxd_block.c); one that crosses pages goes a cell at a time
// and can take most of a frame. So both are kept in one aligned block, wherever the linker puts this.
#define EDGE_BYTES (2 * GUI_COLUMNS * 4)
static U8 edge_room[2 * EDGE_BYTES];

static U32 *EdgeRow(I32 row)
{
    return (U32 *)(((U32)edge_room + EDGE_BYTES - 1) & ~(EDGE_BYTES - 1)) + row * GUI_COLUMNS;
}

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
        I32 x = shown.x;
        I32 y = shown.y;
        I32 w = shown.w;
        I32 h = shown.h;
        ScreenCells(x, y, EdgeRow(0), w);
        if (h > 1) {
            ScreenCells(x, y + h - 1, EdgeRow(1), w);
            ScreenRows(x, y + 1, west, 1, 1, h - 2);
            ScreenRows(x + w - 1, y + 1, east, 1, 1, h - 2);
        }
    }
    visible = false;
}

static U0 DragPaint(class Theme *t)
{
    if (CompactDisplay() || !preview || held_window < 0 || failure || visible) {
        return;
    }
    I32 x = target.x / 8;
    I32 y = target.y / 16;
    I32 w = target.w / 8;
    I32 h = target.h / 16;
    shown.x = x;
    shown.y = y;
    shown.w = w;
    shown.h = h;
    volatile U32 *map = ScreenMap() + y * GUI_COLUMNS + x;
    __builtin_movew(EdgeRow(0), map, w);
    __builtin_movew(EdgeRow(1), map + (h - 1) * GUI_COLUMNS, w);
    if (h > 2) {
        U32 pos = x | ((y + 1) << 8) | ((h - 2) << 16);
        U32 epoch = GraphicsEpoch();
        failure = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GLYPH_READ, pos, (U32)west, epoch);
        if (!failure) {
            failure = DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_GLYPH_READ, pos + w - 1, (U32)east, epoch);
        }
        if (failure) {
            return;
        }
    }
    U32 fg = t->icon;
    U32 bg = t->icon_back;
    U32 side = ScreenCell('|', fg, bg, 0);
    U32 corner = ScreenCell('+', fg, bg, 0);
    U32 line = ScreenCell('-', fg, bg, 0);
    ScreenGlyphFill(x, y + 1, 1, h - 2, side, side);
    ScreenGlyphFill(x + w - 1, y + 1, 1, h - 2, side, side);
    ScreenGlyphFill(x, y + h - 1, w, 1, line, corner);
    __builtin_fillw(chrome_row, line, w);
    chrome_row[0] = corner;
    chrome_row[w - 1] = corner;
    if (sizing) {
        U8 label[20];
        strcpy(label, " ");
        AppendDecimal(label, target.w);
        strcat(label, " x ");
        AppendDecimal(label, target.h);
        strcat(label, " ");
        RowText(2, label, bg, fg, false);
    }
    ScreenCells(x, y, chrome_row, w);
    visible = true;
}

static U0 DragApply(class GuiState *g)
{
    class Pane *p = &g->panes[held_window];
    if (p->x != target.x || p->y != target.y || p->w != target.w || p->h != target.h) {
        defer_console = sizing && live_size && !CompactDisplay();
        DeskMove(p, held_window, target.x, target.y, target.w, target.h);
        if (p->resize_deferred) {
            live_console = held_window;
        }
        defer_console = false;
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
    if (!CompactDisplay() || held_window < 0 || sizing || live_move || !drag_ready || (!preview && !captured)) {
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
    if (CompactDisplay() && held_window >= 0 && !drag_ready && g->presented) {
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
