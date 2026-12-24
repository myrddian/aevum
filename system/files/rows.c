/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

/* What the two tables show, a row at a time: the folders open in the tree, and the folder's entries. */

#define KIND_W 160
#define SIZE_W 120

static void tree_row(void *owner, int32_t row, KitTableRow *out)
{
    static char trash[24];
    const Node *n = &tree.nodes[row];

    (void)owner;
    out->tree = true;
    out->depth = n->depth;
    out->cell[0] = n->name;
    out->icon = KIT_ICON_FOLDER;
    if (tree_is_trash(&tree, row)) {
        out->icon = KIT_ICON_TRASH;
        trash[0] = '\0';
        text_add(trash, sizeof(trash), "Trash");
        if (tree.trashed > 0) {
            text_add(trash, sizeof(trash), " (");
            text_number(trash, sizeof(trash), (uint32_t)tree.trashed);
            text_add(trash, sizeof(trash), ")");
        }
        out->cell[0] = trash;
    } else if (n->open) {
        out->twist = row ? KIT_TWIST_OPEN : KIT_TWIST_NONE;
    } else if (!n->known || !n->leaf) {
        out->twist = KIT_TWIST_SHUT;
    }
}

static uint32_t icon_of(const Entry *e)
{
    switch (e->kind) {
    case KIND_FOLDER:
        return KIT_ICON_FOLDER;
    case KIND_PROGRAM:
        return KIT_ICON_RUN;
    case KIND_OBJECT:
        return KIT_ICON_GEAR;
    default:
        return KIT_ICON_FILE;
    }
}

static void list_row(void *owner, int32_t row, KitTableRow *out)
{
    static char size[24];
    char path[PATH_MAX];
    const Entry *e = folder_at(&folder, row);

    (void)owner;
    text_size(size, sizeof(size), e);
    out->cell[0] = e->name;
    out->cell[1] = kind_name(e);
    out->cell[2] = size;
    out->icon = icon_of(e);
    out->dim = app.clip_cut && path_join(path, folder.path, e->name) && path_same(path, app.clip);
}

static void told(KitObject *table, uint32_t what, int32_t row, void *owner)
{
    bool in_tree = table == app.tree;

    (void)owner;
    kit_damage((KitRect){0, 0, 0, 0});
    if (what == KIT_SELECTED && in_tree) {
        command_add(CMD_WALK, row, 0, 0);
    } else if (what == KIT_TOGGLED || (what == KIT_ACTIVATED && in_tree)) {
        command_add(CMD_TOGGLE, row, 0, 0);
    } else if (what == KIT_ACTIVATED) {
        command_add(CMD_OPEN, 0, 0, 0);
    } else if (what == KIT_HEADING) {
        command_add(CMD_BY_NAME + row, 0, 0, 0);
    } else if (what == KIT_DRAGGED) {
        drag_start();
    }
    /* KIT_CONTEXT is the view's, which has the pointer. */
}

void rows_start(void)
{
    static const KitTableColumn columns[] = {{"Name", 0, false}, {"Kind", KIND_W, false}, {"Size", SIZE_W, true}};

    app.tree = kit_create("Table", told, 0, 0);
    app.list = kit_create("Table", told, 0, 0);
    if (app.tree && app.list) {
        kit_table_columns(app.list, columns, 3);
        kit_table_sorted(app.list, SORT_NAME, false);
    }
}

void rows_list(void)
{
    kit_table_rows(app.list, list_row, folder.count);
    kit_table_sorted(app.list, folder.sort, folder.descending);
    view_mark(app.list->area);
}

void rows_tree(void)
{
    kit_table_rows(app.tree, tree_row, tree.count);
    view_mark(app.tree->area);
}

void rows_choose(KitObject *table, int32_t row)
{
    KitValue v = {KIT_VALUE_INT, row, 0, 0};

    kit_set(table, KIT_PROP_SELECTED, &v);
    view_mark(table->area);
}

int32_t rows_chosen(KitObject *table)
{
    KitValue v = {KIT_VALUE_INT, -1, 0, 0};

    kit_get(table, KIT_PROP_SELECTED, &v);
    return v.number;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
