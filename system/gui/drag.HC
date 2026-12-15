/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Keep the underlying glyph cells intact, including colours and transparency.
// The map is readable. All changes still go through the owned CORE context.
static CoreRect original, target, shown;
static Bool live_move, live_size, visible;
static U32 upper[GUI_COLUMNS], lower[GUI_COLUMNS], west[GUI_PANE_ROWS], east[GUI_PANE_ROWS];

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
        ScreenCells(x, y, upper, w);
        if (h > 1) {
            ScreenCells(x, y + h - 1, lower, w);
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
    __builtin_movew(upper, map, w);
    __builtin_movew(lower, map + (h - 1) * GUI_COLUMNS, w);
    for (I32 i = 0; i < h - 2; i++) {
        map += GUI_COLUMNS;
        west[i] = map[0];
        east[i] = map[w - 1];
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
        w = DeskClamp(x, DESK_MIN_W, GUI_WIDTH - p->x);
        h = DeskClamp(y, DESK_MIN_H, DESK_BOTTOM - p->y);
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
            failure = draw_copy(&draft, snapshot, 0, 0, composite, drag_source, 0);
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

static U0 DesktopOverlay()
{
    if (captured) {
        CoreRect src = {0, 0, drag_source.w, drag_source.h};
        failure = draw_copy(&draft, raster_page, target.x, target.y, snapshot, src, 0);
    } else if (preview && held_window >= 0 && (sizing || drag_ready)) {
        DragStroke(target.x, target.y, target.w, 2);
        DragStroke(target.x, target.y + target.h - 2, target.w, 2);
        DragStroke(target.x, target.y, 2, target.h);
        DragStroke(target.x + target.w - 2, target.y, 2, target.h);
    }
    if (!failure && pointer_seen && art && gui.pointer_y < GUI_HEIGHT) {
        CoreRect cursor = {400, 32, 16, 19};
        failure = draw_key(&draft, raster_page, gui.pointer_x, gui.pointer_y, art, cursor, 0, 0);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
