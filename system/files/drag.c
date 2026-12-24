/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

/* Dragging one item onto a folder, in the tree or in the list. The folder that would take it lights up,
 * and the status line says what a release would do. */

#define KEY_ESCAPE 41u

void drag_start(void)
{
    command_chosen(app.drag);
    app.drop[0] = '\0';
    app.dragging = app.drag[0] && !edit_busy() && !path_fixed(app.drag);
}

/* The folder at row of table, or empty when that is not one that can take what is dragged. */
static void target(KitObject *table, int32_t row, char *out)
{
    char parent[PATH_MAX];
    const Entry *e = table == app.list ? folder_at(&folder, row) : 0;

    out[0] = '\0';
    if (row < 0) {
        return;
    }
    if (table == app.tree) {
        tree_path(&tree, row, out);
    } else if (!e || e->kind != KIND_FOLDER || !path_join(out, folder.path, e->name)) {
        out[0] = '\0';
        return;
    }
    path_parent(parent, app.drag);
    bool in_trash = path_within(out, path_trash);
    if (path_same(out, parent) || path_within(out, app.drag) || path_protected(out) ||
        (in_trash && (!path_same(out, path_trash) || path_within(app.drag, path_trash)))) {
        out[0] = '\0';
    }
}

static void stop(void)
{
    kit_table_mark(app.tree, -1);
    kit_table_mark(app.list, -1);
    app.dragging = false;
}

static void follow(int32_t x, int32_t y)
{
    int32_t in_tree = kit_table_row_at(app.tree, x, y);
    int32_t in_list = kit_table_row_at(app.list, x, y);

    target(in_tree >= 0 ? app.tree : app.list, in_tree >= 0 ? in_tree : in_list, app.drop);
    kit_table_mark(app.tree, app.drop[0] ? in_tree : -1);
    kit_table_mark(app.list, app.drop[0] && in_tree < 0 ? in_list : -1);
}

bool drag_event(const KitEvent *e)
{
    if (e->kind == KIT_EV_MOTION) {
        follow(e->x, e->y);
        return true;
    }
    if (e->kind == KIT_EV_BUTTON && !e->pressed) {
        follow(e->x, e->y);
        stop();
        if (app.drop[0]) {
            command_add(CMD_DROP, 0, 0, 0);
        }
        return true;
    }
    if (e->kind == KIT_EV_KEY && e->pressed && e->code == KEY_ESCAPE) {
        stop();
        app.drop[0] = '\0';
        return true;
    }
    return e->kind != KIT_EV_TIMER && e->kind != KIT_EV_FOCUS && e->kind != KIT_EV_CLOSE;
}

void drag_drop(const char *from)
{
    if (path_same(app.drop, path_trash)) {
        bin_put(from);
    } else {
        edit_transfer(WORK_MOVE, from, app.drop, false);
    }
    app.drop[0] = '\0';
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
