/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

/* The window's contents: the toolbar and the path field above, the tree and the list side by side, and
 * the status line. It places and draws them and gives each its events. */

#define MARGIN 8
#define BAR_W 220
#define BAR_H 26
#define FIELD_X 236
#define FIELD_H 20
#define PANES_Y 40
#define STATUS_H 24
#define STOP_W 72
#define TREE_PART 268 /* of a thousand */
#define BUTTON_LEFT 1u
#define BUTTON_RIGHT 3u
#define KEY_ENTER 40u
#define KEY_ESCAPE 41u
#define KEY_BACKSPACE 42u
#define KEY_TAB 43u
#define KEY_F2 59u
#define KEY_DELETE 76u
#define KEY_RIGHT 79u
#define KEY_LEFT 80u
#define KEY_PAD_ENTER 88u
#define CHAR_COPY 3u
#define CHAR_PASTE 22u
#define CHAR_CUT 24u

typedef struct {
    KitObject base;
    KitObject *grab; /* the control that a press went to, until the release */
    KitObject *over; /* and the one the pointer is on */
} View;

static char left[128], right[64]; /* the status line */

bool view_inside(KitRect a, int32_t x, int32_t y)
{
    return x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h;
}

void view_mark(KitRect r)
{
    if (app.window) {
        kit_window_damage(app.window, r);
    }
}

void view_text(KitCanvas *canvas, int32_t x, int32_t y, const char *s, int32_t room, uint8_t ink, uint8_t paper)
{
    int32_t n = (int32_t)strlen(s);

    n = n > room ? room : n;
    if (n > 0) {
        kit_text_styled(canvas, x, y, s, n, canvas->theme->role[ink], canvas->theme->role[paper], true);
    }
}

static KitRect status_area(void)
{
    KitRect a = app.view->area;
    return (KitRect){0, a.h - STATUS_H, a.w, STATUS_H};
}

static void view_draw(KitObject *self, KitCanvas *canvas)
{
    KitRect s = status_area();
    int32_t y = s.y + (STATUS_H - KIT_GLYPH_H) / 2;
    int32_t end = s.w - MARGIN - (edit_busy() ? STOP_W : (int32_t)strlen(right) * KIT_GLYPH_W);

    kit_fill(canvas, self->area, KIT_ROLE_BAR);
    kit_draw(app.bar, canvas);
    kit_draw(app.where, canvas);
    kit_draw(app.panes, canvas);
    view_text(canvas, MARGIN, y, left, (end - 2 * MARGIN) / KIT_GLYPH_W, KIT_ROLE_INK, KIT_ROLE_BAR);
    if (edit_busy()) {
        kit_draw(app.stop, canvas);
    } else {
        view_text(canvas, end, y, right, sizeof(right), KIT_ROLE_INK, KIT_ROLE_BAR);
    }
}

static void view_place(KitObject *self, KitRect a)
{
    int32_t panes = a.h - PANES_Y - STATUS_H;

    (void)self;
    kit_place(app.bar, (KitRect){MARGIN - 2, MARGIN - 3, BAR_W, BAR_H});
    kit_place(app.where, (KitRect){FIELD_X, MARGIN, a.w - FIELD_X - MARGIN, FIELD_H});
    kit_place(app.panes, (KitRect){MARGIN, PANES_Y, a.w - 2 * MARGIN, panes > 0 ? panes : 0});
    kit_place(app.stop, (KitRect){a.w - MARGIN - STOP_W, a.h - STATUS_H + 1, STOP_W, STATUS_H - 2});
}

/* What is chosen, or what is being done, on the left, and the folder's items and the free space. */
void view_status(void)
{
    char l[sizeof(left)] = "";
    char r[sizeof(right)] = "";
    char size[24] = "";
    const Entry *e = folder_at(&folder, rows_chosen(app.list));

    if (edit_busy()) {
        edit_status(l, sizeof(l));
    } else if (app.dragging && app.drop[0]) {
        text_add(l, sizeof(l), path_same(app.drop, path_trash) ? "Move to Trash" : "Move to ");
        text_add(l, sizeof(l), path_same(app.drop, path_trash) ? "" : app.drop);
    } else if (e) {
        text_add(l, sizeof(l), e->name);
        text_add(l, sizeof(l), "   ");
        text_add(l, sizeof(l), kind_name(e));
        text_size(size, sizeof(size), e);
        if (size[0]) {
            text_add(l, sizeof(l), ", ");
            text_add(l, sizeof(l), size);
            text_add(l, sizeof(l), e->kind == KIND_FOLDER ? "" : " bytes");
        }
    }
    text_number(r, sizeof(r), (uint32_t)folder.count);
    if (folder.left_out) {
        text_add(r, sizeof(r), " of ");
        text_number(r, sizeof(r), (uint32_t)(folder.count + folder.left_out));
    }
    text_add(r, sizeof(r), folder.count == 1 && !folder.left_out ? " item   " : " items   ");
    text_free(r, sizeof(r), app.free);
    if (strcmp(l, left) != 0 || strcmp(r, right) != 0) {
        strcpy(left, l);
        strcpy(right, r);
        view_mark(status_area());
    }
}

void view_focus(KitObject *control)
{
    KitValue v = {KIT_VALUE_INT, 0, 0, 0};

    app.focus = control;
    v.number = control == app.tree;
    kit_set(app.tree, KIT_PROP_ENABLED, &v);
    v.number = control == app.list;
    kit_set(app.list, KIT_PROP_ENABLED, &v);
    view_mark(app.panes->area);
}

static KitObject *control_at(int32_t x, int32_t y)
{
    KitObject *controls[4] = {app.bar, app.where, app.panes, edit_busy() ? app.stop : 0};

    for (int32_t i = 0; i < 4; i++) {
        if (controls[i] && view_inside(controls[i]->area, x, y)) {
            return controls[i];
        }
    }
    return 0;
}

static void give(KitObject *control, const KitEvent *e)
{
    if (control) {
        kit_event(control, e);
        if (control == app.where || control == app.stop) {
            view_mark(control->area);
        }
    }
}

static void press(View *v, const KitEvent *e)
{
    KitObject *table = view_inside(app.tree->area, e->x, e->y)   ? app.tree
                       : view_inside(app.list->area, e->x, e->y) ? app.list
                                                                 : 0;

    v->grab = control_at(e->x, e->y);
    if (table || v->grab == app.where) {
        view_focus(table ? table : app.where);
    }
    if (e->code == BUTTON_RIGHT && !table) {
        v->grab = 0;
        return;
    }
    give(v->grab, e);
    if (e->code == BUTTON_RIGHT) {
        v->grab = 0;
        command_add(CMD_CONTEXT, table == app.tree, e->x, e->y);
    }
}

static void pointer(View *v, const KitEvent *e)
{
    if (e->kind == KIT_EV_BUTTON && e->pressed) {
        press(v, e);
    } else if (e->kind == KIT_EV_BUTTON) {
        give(v->grab, e);
        v->grab = 0;
    } else if (v->grab) {
        give(v->grab, e);
    } else {
        KitObject *now = control_at(e->x, e->y);
        if (v->over != now) {
            give(v->over, e);
        }
        v->over = now;
        give(now, e);
    }
}

/* The keys of the tree that open and shut folders. */
static bool tree_key(uint32_t code)
{
    int32_t node = rows_chosen(app.tree);

    if (app.focus != app.tree || node < 0 || (code != KEY_LEFT && code != KEY_RIGHT)) {
        return false;
    }
    if (tree.nodes[node].open != (code == KEY_RIGHT)) {
        command_add(node ? CMD_TOGGLE : CMD_NONE, node, 0, 0);
    } else if (code == KEY_LEFT) {
        command_add(CMD_UP, 0, 0, 0);
    }
    return true;
}

static void field_key(const KitEvent *e)
{
    if (e->code == KEY_ENTER || e->code == KEY_PAD_ENTER) {
        command_add(CMD_TYPED, 0, 0, 0);
    } else if (e->code == KEY_ESCAPE) {
        KitValue v = {KIT_VALUE_TEXT, 0, folder.path, 0};
        kit_set(app.where, KIT_PROP_TEXT, &v);
        view_focus(app.list);
        view_mark(app.where->area);
    } else {
        give(app.where, e);
    }
}

static void key(const KitEvent *e)
{
    if (e->code == KEY_TAB) {
        view_focus(app.focus == app.where ? app.tree : app.focus == app.tree ? app.list : app.where);
    } else if (app.focus == app.where) {
        field_key(e);
    } else if (e->code == KEY_BACKSPACE) {
        command_add(CMD_UP, 0, 0, 0);
    } else if (e->code == KEY_DELETE) {
        command_add(path_within(folder.path, path_trash) ? CMD_DELETE : CMD_TRASH, 0, 0, 0);
    } else if (e->code == KEY_F2) {
        command_add(CMD_RENAME, 0, 0, 0);
    } else if (e->code == KEY_ESCAPE) {
        command_add(CMD_STOP, 0, 0, 0);
    } else if (!tree_key(e->code)) {
        give(app.focus, e);
    }
}

static void character(const KitEvent *e)
{
    if (app.focus == app.where) {
        give(app.where, e);
    } else if (e->code == CHAR_CUT) {
        command_add(CMD_CUT, 0, 0, 0);
    } else if (e->code == CHAR_COPY) {
        command_add(CMD_COPY, 0, 0, 0);
    } else if (e->code == CHAR_PASTE) {
        command_add(CMD_PASTE, 0, 0, 0);
    }
}

/* One step of the window can bring several keys and presses. What the last one asked for is done before
 * the next is looked at, so that a fast Down and Delete deletes what Down chose. Returns whether a
 * question or a menu came up, which the window gives the event to. */
static bool catch_up(const View *v, const KitEvent *e)
{
    bool acts = e->kind == KIT_EV_CHAR || ((e->kind == KIT_EV_KEY || e->kind == KIT_EV_BUTTON) && e->pressed) ||
                (e->kind == KIT_EV_MOTION && v->grab);

    if (!acts || app.act_count == 0) {
        return false;
    }
    command_run();
    return ask_up() || (app.popup && !app.popup_done);
}

static bool view_event(KitObject *self, const KitEvent *e)
{
    View *v = (View *)self;

    if (catch_up(v, e)) {
        v->grab = 0;
        return true;
    }
    if (app.dragging && drag_event(e)) {
        v->grab = 0;
        kit_window_scoped(app.window);
        return true;
    }
    switch (e->kind) {
    case KIT_EV_MOTION:
    case KIT_EV_BUTTON:
        pointer(v, e);
        break;
    case KIT_EV_WHEEL:
        give(control_at(e->x, e->y), e);
        break;
    case KIT_EV_KEY:
        if (e->pressed) {
            key(e);
        }
        break;
    case KIT_EV_CHAR:
        character(e);
        break;
    case KIT_EV_MENU:
        command_add(e->code == DESKTOP_FILES_GO ? CMD_WHERE : (Command)e->code, 0, 0, 0);
        break;
    case KIT_EV_TIMER:
        kit_event(app.bar, e);
        kit_event(app.panes, e);
        return false;
    default:
        return false;
    }
    if (app.act_count == 0 && !app.dragging) {
        menus_settle(); /* the buttons and the status line are drawn with the row chosen, not after it */
        view_status();
    }
    /* All that an event changes here is marked with view_mark or by the control itself. */
    kit_window_scoped(app.window);
    return true;
}

static void view_destroy(KitObject *self)
{
    (void)self;
    kit_destroy(app.bar);
    kit_destroy(app.where);
    kit_destroy(app.panes);
    kit_destroy(app.stop);
}

static const KitClassTable view_class = {KIT_OBJECT_V2, "FilesView", sizeof(View), 0, view_destroy, 0,
                                         view_place,    view_draw,   view_event,   0, 0,            0};

static void clicked(KitObject *control, uint32_t what, int32_t command, void *owner)
{
    (void)control;
    (void)owner;
    kit_damage((KitRect){0, 0, 0, 0});
    if (what == KIT_CLICKED) {
        command_add((Command)command, 0, 0, 0);
    }
}

static void fill_bar(void)
{
    static const struct {
        uint32_t icon;
        int32_t command;
        const char *tip;
    } items[] = {{KIT_ICON_ARROW_LEFT, CMD_BACK, "Back"},
                 {KIT_ICON_ARROW_RIGHT, CMD_FORWARD, "Forward"},
                 {KIT_ICON_ARROW_UP, CMD_UP, "Up"},
                 {0, CMD_NONE, 0},
                 {KIT_ICON_FOLDER, CMD_NEW_FOLDER, "New Folder"},
                 {0, CMD_NONE, 0},
                 {KIT_ICON_CUT, CMD_CUT, "Cut"},
                 {KIT_ICON_COPY, CMD_COPY, "Copy"},
                 {KIT_ICON_PASTE, CMD_PASTE, "Paste"},
                 {0, CMD_NONE, 0},
                 {KIT_ICON_TRASH, CMD_TRASH, "Move to Trash"}};

    for (uint32_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        if (items[i].tip) {
            kit_iconbar_add(app.bar, items[i].icon, items[i].command, items[i].tip);
        } else {
            kit_iconbar_separator(app.bar);
        }
    }
}

KitObject *view_create(void)
{
    KitValue smooth = {KIT_VALUE_INT, 1, 0, 0};
    KitValue label = {KIT_VALUE_TEXT, 0, "Cancel", 0};

    if (!kit_register(&view_class)) {
        return 0;
    }
    rows_start();
    app.view = kit_create("FilesView", 0, 0, 0);
    app.bar = kit_create("IconBar", clicked, 0, 0);
    app.where = kit_create("TextField", 0, 0, 0);
    app.panes = kit_create("Split", 0, 0, 0);
    app.stop = kit_create("Button", clicked, 0, CMD_STOP);
    if (!app.view || !app.bar || !app.where || !app.panes || !app.stop || !app.tree || !app.list) {
        return 0;
    }
    fill_bar();
    kit_split_set(app.panes, app.tree, app.list, false, TREE_PART);
    kit_set(app.where, KIT_PROP_SMOOTH, &smooth);
    kit_set(app.stop, KIT_PROP_SMOOTH, &smooth);
    kit_set(app.stop, KIT_PROP_TEXT, &label);
    return app.view;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
