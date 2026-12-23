/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

// Desktop input and glyph-plane chrome. The task strip uses slot order
// so buttons stay put even when a click changes the stacking order.
// The taskbar on TaskRow, row 46, or the screen's last row on the V2 display, which has no bottom
// rows (rows_gone): the MAIN and DESKTOP switch, DESKTOP pressed as it is shown, then a button for
// each window, from cell 16, every 18 cells, or closer once more than six are open, so that every
// window always has one (TaskWidth). MAIN takes x 0 to 47 and DESKTOP 48 to 119. Windows
// stay above it (DESK_BOTTOM); the System corner's window list (syscorner.HC) lists them too.
#define DESK_TASK_WIDTH 18
#define DESK_TASK_FIRST 16
#define DESK_SWITCH_END 48

static U8 *DeskName(class Pane *p)
{
    if (!strcmp(p->title, OBJECT_LISP)) {
        return "Lisp Listener";
    }
    U8 *name = strrchr(p->title, '/');
    return name && name[1] ? name + 1 : p->title;
}

static U0 DeskTitle(class Pane *p, class Theme *t)
{
    U32 ink = p->focused ? t->icon_back : t->title_text;
    U32 paper = p->focused ? t->icon : t->title;
    I32 cols = p->w / GUI_CELL_W;
    I32 at = cols - 12;
    U8 label[GUI_PATH_MAX + 20];

    // The text ring reserves one extra row for the title. Reuse it
    // when a covering window moves away or an inspector closes.
    U32 *saved = NULL;
    if (p->kind == PANE_TEXT && p->words && cols == p->columns) {
        saved = p->words + p->rows * cols;
        if (!p->title_dirty && p->inks == pane_inks) {
            ScreenCells(p->x / 8, p->y / 16, saved, cols);
            return;
        }
    }
    // Workstation uses the same white for icons and inactive titles.
    if (p->focused && SameColour(t, paper, t->title)) {
        ink = t->title;
        paper = t->title_text;
    }
    RowClear(ink, paper);
    strcpy(label, DeskName(p));
    if (p->done) {
        strcat(label, p->code < 0 ? "  done -" : "  done ");
        AppendDecimal(label, p->code < 0 ? -p->code : p->code);
    }
    if (Workstation(t)) {
        label[at - 4] = 0;
        __builtin_fillw(chrome_row, ScreenCell(32, 64, 0, 1), cols);
        I32 left = 4 + (at - 4 - strlen(label)) / 2;
        RowText(left, label, 64, 0, false);
        for (I32 i = left; i < at; i++) {
            chrome_row[i] |= COMPACT_TRANSPARENT;
        }
    } else {
        RowText(2, label, ink, paper, t->upper);
        RowText(at, p->zoomed ? "   [_][=]" : "[#][_][+]", ink, paper, false);
        RowText(cols - 3, "[X]", t->bar_text, t->bar, false);
    }
    if (saved) {
        __builtin_movew(saved, chrome_row, cols);
    }
    ScreenCells(p->x / 8, p->y / 16, chrome_row, cols);
    p->title_dirty = false;
}

// The cells from one button to the next. The last is a gap, but not when they are closer than usual.
static I32 TaskWidth()
{
    I32 width = (GUI_COLUMNS - DESK_TASK_FIRST) / (stack_size ? stack_size : 1);

    return width < DESK_TASK_WIDTH ? width : DESK_TASK_WIDTH;
}

static I32 TaskSlot(class GuiState *g, I32 button)
{
    for (I32 i = 0; i < GUI_PANES_MAX; i++) {
        if (g->panes[i].used && g->panes[i].frame == g->frame && button-- == 0) {
            return i;
        }
    }
    return -1;
}

static U0 DeskTasks(class GuiState *g)
{
    class Theme *t = &g->theme;
    Bool styled = Workstation(t);
    if (styled) {
        __builtin_fillw(chrome_row, COMPACT_EMPTY, GUI_COLUMNS);
        ScreenFill(0, TaskRow() * 16, GUI_WIDTH, 16, 68);
        ArtButton(0, TaskRow() * 16, DESK_SWITCH_END, false);
        ArtText(1, "MAIN", 64);
        ArtButton(DESK_SWITCH_END, TaskRow() * 16, 72, true);
        ArtText(7, "DESKTOP", 64);
    } else {
        RowClear(t->bar_text, t->bar);
        RowText(0, " MAIN ", t->icon, t->icon_back, false);
        RowText(6, " DESKTOP ", t->icon_back, t->icon, false);
    }
    I32 width = TaskWidth();
    I32 gap = width == DESK_TASK_WIDTH;
    U8 blank[DESK_TASK_WIDTH];
    memset(blank, ' ', width - 1);
    blank[width - 1] = 0;
    for (I32 i = 0; i < stack_size; i++) {
        I32 slot = TaskSlot(g, i);
        if (slot >= 0) {
            class Pane *p = &g->panes[slot];
            I32 x = DESK_TASK_FIRST + i * width;
            U8 label[DESK_TASK_WIDTH];
            // The label follows the light, or in cells the > or -, and ends before the gap.
            strncpy(label, DeskName(p), width - 3 - gap);
            label[width - 3 - gap] = 0;
            Bool hidden = p->hidden && !(captured && slot == held_window);
            if (styled) {
                ArtTask(x * 8, (width - gap) * 8, p->focused, hidden);
                ArtText(x + 3, label, hidden ? 71 : 64);
                continue;
            }
            U32 bg = p->focused ? t->icon : t->icon_back;
            U32 fg = p->focused ? t->icon_back : t->icon;
            // Close buttons keep a cell between them too, so their mark starts a cell earlier.
            I32 mark = x + gap;
            RowText(x, blank, fg, bg, false);
            RowText(mark, hidden ? "-" : ">", fg, bg, false);
            RowText(mark + 2, label, fg, bg, t->upper);
        }
    }
    RowPut(TaskRow());
}

static U0 DeskLabels(class GuiState *g)
{
    class Theme *t = &g->theme;
    if (object_parent >= 0) {
        RowClear(t->icon_back, t->icon);
        RowText(1, "[Up]", t->icon_back, t->icon, false);
        RowText(6, objects[object_parent].label, t->icon_back, t->icon, t->upper);
        ScreenCells(1, 1, chrome_row, 14);
    }
    for (I32 i = 0; i < ObjectVisible(); i++) {
        class DeskObject *o = &objects[object_start + i];
        if (!Workstation(t) && IconFind(t, o->icon) < 0) {
            U32 initial = ScreenCell(o->label[0], t->title_text, t->title, 0);
            ScreenCells(7, 4 + i * 5, &initial, 1);
        }
        if (o->error || !strcmp(o->kind, "shadow")) {
            U32 badge = ScreenCell(o->error ? '!' : '>', t->bar_text, t->bar, 0);
            ScreenCells(9, 5 + i * 5, &badge, 1);
        }
        RowClear(t->icon, t->icon_back);
        I32 x = strlen(o->label) >= 11 ? 0 : 5 - strlen(o->label) / 2;
        RowText(x, o->label, t->icon, t->icon_back, t->upper);
        ScreenCells(2, 6 + i * 5, chrome_row, 11);
    }
    RowClear(t->icon, t->icon_back);
    if (object_problem) {
        RowText(1, object_problem, t->icon, t->icon_back, false);
    } else if (object_end - object_first > OBJECT_PAGE) {
        U8 page[20];
        strcpy(page, " [Next]  ");
        AppendDecimal(page, 1 + (object_start - object_first) / OBJECT_PAGE);
        strcat(page, "/");
        AppendDecimal(page, (object_end - object_first + OBJECT_PAGE - 1) / OBJECT_PAGE);
        RowText(0, page, t->icon, t->icon_back, false);
    } else {
        RowText(1, "RMB  Inspect", t->icon, t->icon_back, false);
    }
    ScreenCells(1, 43, chrome_row, object_problem ? 24 : 14);
    if (!object_problem) {
        RowClear(t->icon_back, t->icon);
        RowText(1, "[New folder]", t->icon_back, t->icon, false);
        ScreenCells(1, 44, chrome_row, 14);
    }
}

static U0 DeskSelect(class GuiState *g, I32 slot)
{
    if (g->focus != slot || g->panes[slot].hidden) {
        FocusSet(g, slot);
    } else {
        WindowDamage(g, &g->panes[slot]);
        g->panes[slot].hidden = true;
        FocusSet(g, DeskTop(g));
    }
}

// One hit test for the button action and its pointer artwork.
static I32 TitleAction(class Pane *p, I32 x)
{
    I32 right = p->x + p->w - x;
    if (right <= DESK_BUTTON) {
        return POINTER_CLOSE;
    }
    if (right <= 2 * DESK_BUTTON) {
        return p->zoomed ? POINTER_RESTORE : POINTER_ZOOM;
    }
    if (right <= 3 * DESK_BUTTON) {
        return POINTER_MIN;
    }
    if (p->zoomed) {
        return POINTER_ARROW;
    }
    return right <= 4 * DESK_BUTTON ? POINTER_SIZE : POINTER_MOVE;
}

static I32 DeskCursor(class GuiState *g)
{
    if (held_window >= 0) {
        return sizing ? POINTER_SIZE : POINTER_MOVE;
    }
    if (!ON_DESK(g) || inspected >= 0 || capture_port || scroll_drag || held_object >= 0) {
        return POINTER_ARROW;
    }
    I32 slot = DeskHit(g);
    if (slot < 0 || g->pointer_y >= g->panes[slot].y + GUI_CELL_H) {
        return POINTER_ARROW;
    }
    return TitleAction(&g->panes[slot], g->pointer_x);
}

// All window actions live on the title strip, keeping the entire client
// surface available for painting, including its bottom right pixel.
static U0 DeskPress(class GuiState *g, I32 slot)
{
    I32 x = g->pointer_x;
    I32 y = g->pointer_y;
    CmdlineFocus(g, false);
    if (y / 16 == TaskRow()) {
        I32 at = x - 8 * DESK_TASK_FIRST;
        I32 width = 8 * TaskWidth();
        I32 gap = width == 8 * DESK_TASK_WIDTH ? 8 : 0;
        if (x < DESK_SWITCH_END) {
            FrameSwitch(g, "MAIN");
        } else if (at >= 0 && at % width < width - gap) {
            slot = TaskSlot(g, at / width);
            if (slot >= 0) {
                DeskSelect(g, slot);
            }
        }
        return;
    }
    if (slot < 0) {
        FolderPress(g);
        return;
    }
    class Pane *p = &g->panes[slot];
    I32 action = TitleAction(p, x);
    if (action == POINTER_CLOSE) {
        DeskCloseBox(g, slot);
        return;
    }
    FocusSet(g, slot);
    if (action == POINTER_ZOOM || action == POINTER_RESTORE) {
        DeskZoom(g, slot);
    } else if (action == POINTER_MIN) {
        DeskSelect(g, slot);
    } else if (action == POINTER_SIZE || action == POINTER_MOVE) {
        DragBegin(p, slot, action == POINTER_SIZE, x, y);
    }
}

// Consume both ends of a chrome click. A release after a close or move
// must never start interacting with the newly exposed application.
static Bool DeskPointer(class GuiState *g, U32 event)
{
    if (event >> 24 == ROUTE_MOTION) {
        if (!swallow && !capture_port) {
            return false;
        }
        g->pointer_x = event & 1023;
        g->pointer_y = (event >> 10) & 1023;
        if (held_object >= 0) {
            g->dirty |= GUI_DIRTY_CMDLINE;
        }
        if (capture_port && !swallow) {
            I32 hit = DeskHit(g);
            if (hit >= 0 && g->panes[hit].events == capture_port) {
                RouteToPixels(g, event);
            }
        }
        return true;
    }
    if ((event & 255) != ROUTE_LEFT) {
        if (!swallow && !capture_port && (event & 255) == 3 && (event & ROUTE_PRESSED) && DeskHit(g) < 0) {
            inspected = ObjectHit(g);
            if (inspected >= 0) {
                CmdlineFocus(g, false);
                InspectDamage();
                return true;
            }
        }
        return swallow;
    }
    if (!(event & ROUTE_PRESSED)) {
        if (swallow) {
            if (held_object >= 0) {
                g->dirty |= GUI_DIRTY_CMDLINE;
                FolderRelease(g);
            } else {
                DragEnd(g);
            }
            DeskCancel();
            return true;
        }
        return false;
    }
    I32 row = g->pointer_y / 16;
    if (row == GUI_BAR_ROW || (row == GUI_CMDLINE_ROW && !rows_gone)) {
        return false;
    }
    I32 slot = DeskHit(g);
    if (slot >= 0 && g->pointer_y >= g->panes[slot].y + GUI_CELL_H) {
        return false;
    }
    swallow = true;
    DeskPress(g, slot);
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
