/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

/* Where the window is, and how it gets elsewhere. */

#define LOOK_MS 50 /* how long a turn may look at entries */
#define AGAIN 8    /* the entries looked at again each second, once all are known, */
#define AGAIN_MS 8 /* for about this long: a folder must be listed to be counted */

Folder folder;
Tree tree;

static void show_path(void)
{
    KitValue v = {KIT_VALUE_TEXT, 0, folder.path, 0};

    kit_set(app.where, KIT_PROP_TEXT, &v);
    view_mark(app.where->area);
}

/* Shows path without a word in the history. choose is the name to choose there, or null. */
static int32_t show(const char *path, const char *choose)
{
    int32_t status = folder_read(&folder, path);

    if (status < 0) {
        return status;
    }
    int32_t node = tree_show(&tree, folder.path);
    char own[PATH_MAX];
    tree_path(&tree, node, own);
    if (path_same(own, folder.path)) {
        strcpy(folder.path, own); /* as the disk writes it, however it was typed */
    }
    rows_tree();
    rows_choose(app.tree, node);
    rows_choose(app.list, -1);
    rows_list();
    if (choose) {
        rows_choose(app.list, folder_row(&folder, choose));
    }
    show_path();
    return 0;
}

static void remember(void)
{
    if (app.history_count && path_same(app.history[app.history_at], folder.path)) {
        return;
    }
    if (app.history_count && app.history_at == HISTORY_MAX - 1) {
        memmove(app.history[0], app.history[1], sizeof(app.history) - PATH_MAX);
        app.history_at--;
    }
    app.history_at = app.history_count ? app.history_at + 1 : 0;
    strcpy(app.history[app.history_at], folder.path);
    app.history_count = app.history_at + 1;
}

static bool go(const char *path, const char *choose)
{
    int32_t status = show(path, choose);

    if (status < 0) {
        ask_say("Cannot show ", *path_name(path) ? path_name(path) : path, "");
        ask_line(status == KERR_NO_SPACE ? "It holds too much to list." : text_error(status), "", "");
        show_path();
        return false;
    }
    remember();
    return true;
}

bool browse_go(const char *path)
{
    return go(path, 0);
}

void browse_to(const char *path)
{
    char parent[PATH_MAX];

    path_parent(parent, path);
    if (go(parent, path_name(path))) {
        view_focus(app.list);
    }
}

void browse_step(int32_t by)
{
    int32_t at = app.history_at + by;

    if (at >= 0 && at < app.history_count) {
        int32_t status = show(app.history[at], path_within(folder.path, app.history[at]) ? path_name(folder.path) : 0);
        if (status == 0) {
            app.history_at = at;
        } else {
            ask_say("Cannot show ", app.history[at], "");
            ask_line(text_error(status), "", "");
        }
    }
}

void browse_up(void)
{
    char from[PATH_MAX];

    if (strcmp(folder.path, "/") != 0) {
        strcpy(from, folder.path);
        browse_to(from);
    }
}

void browse_typed(void)
{
    KitValue v = {KIT_VALUE_TEXT, 0, "", 0};
    char path[PATH_MAX];
    KFileStat stat;

    kit_get(app.where, KIT_PROP_TEXT, &v);
    if (v.text[0] == '/') {
        strcpy(path, v.text); /* the field holds 127 bytes */
    } else if (!path_join(path, folder.path, v.text)) {
        return;
    }
    path_clean(path);
    if (FileStat(path, &stat) == 0 && !stat.is_dir) {
        browse_to(path);
    } else if (browse_go(path)) {
        view_focus(app.list);
    }
}

void browse_walk(int32_t node)
{
    char path[PATH_MAX];

    if (node < 0 || node >= tree.count) {
        rows_choose(app.tree, tree_find(&tree, folder.path));
        return;
    }
    tree_path(&tree, node, path);
    if (tree_is_trash(&tree, node) && !path_is_folder(path)) {
        DirMake(path);
    }
    if (!browse_go(path)) {
        rows_choose(app.tree, tree_find(&tree, folder.path));
    }
}

void browse_toggle(int32_t node)
{
    char path[PATH_MAX];

    if (node < 0 || node >= tree.count) {
        return;
    }
    tree_path(&tree, node, path);
    if (tree.nodes[node].open) {
        tree_shut(&tree, node);
    } else {
        tree_open(&tree, node);
    }
    rows_tree();
    if (!tree.nodes[node].open && path_within(folder.path, path) && !path_same(folder.path, path)) {
        browse_go(path); /* the folder shown went out of sight */
        tree_shut(&tree, node);
        rows_tree();
    }
    rows_choose(app.tree, tree_find(&tree, folder.path));
}

/* Goes where the desktop says, when it has asked since the last time. */
void browse_where(void)
{
    DesktopFile f;

    if (desk_where(&f) == 0 && f.how != app.request) {
        app.request = f.how;
        if (f.path[0]) {
            browse_go(f.path);
        }
    }
}

/* Keeps what is chosen, wherever the new order puts it. */
static void sort_again(void)
{
    const Entry *e = folder_at(&folder, rows_chosen(app.list));

    folder_sort(&folder);
    rows_list();
    if (e) {
        rows_choose(app.list, folder_row(&folder, e->name));
    }
}

void browse_sort(Sort sort)
{
    folder.descending = folder.sort == sort && !folder.descending;
    folder.sort = sort;
    sort_again();
}

void browse_reload(const char *choose)
{
    char name[NAME_MAX];
    const Entry *e = folder_at(&folder, rows_chosen(app.list));

    name[0] = '\0';
    if (choose || e) {
        strcpy(name, choose ? choose : e->name);
    }
    int32_t status = folder_read(&folder, folder.path);
    while (status == KERR_NOT_FOUND && strcmp(folder.path, "/") != 0) {
        char parent[PATH_MAX]; /* the folder went, so the nearest one that is left */
        path_parent(parent, folder.path);
        strcpy(folder.path, parent);
        status = path_is_folder(parent) ? show(parent, 0) : KERR_NOT_FOUND;
    }
    tree_refresh(&tree, folder.path);
    rows_tree();
    int32_t node = tree_find(&tree, folder.path);
    rows_choose(app.tree, node < 0 ? tree_show(&tree, folder.path) : node);
    rows_list();
    rows_choose(app.list, name[0] ? folder_row(&folder, name) : -1);
}

/* The kernel holds the table of one disk at a time and reads it anew for each turn to another, so this
 * asks all it wants of the disk shown before it goes back to the one with the Trash. DiskFree counts for
 * the disk of the current folder, which the program leaves at once, as a program's current folder cannot
 * be deleted. */
void browse_check(void)
{
    int32_t trashed = tree.trashed;

    DirChange(folder.path);
    app.free = DiskFree();
    if (folder_changed(&folder)) {
        browse_reload(0);
    }
    uint32_t start = TimeMs();
    for (int32_t i = 0; i < AGAIN && folder.looked >= folder.count && (i == 0 || TimeMs() - start < AGAIN_MS); i++) {
        view_mark(kit_table_row_area(app.list, folder_look(&folder)));
    }
    DirChange("/");
    tree.trashed = trash_count();
    if (tree.trashed != trashed) {
        rows_tree();
    }
}

bool browse_look(void)
{
    uint32_t start = TimeMs();

    while (TimeMs() - start < LOOK_MS) {
        if (folder.looked < folder.count) {
            view_mark(kit_table_row_area(app.list, folder_look(&folder)));
            if (folder.looked == folder.count && folder.sort != SORT_NAME) {
                sort_again();
            }
        } else {
            int32_t node = tree_look(&tree);
            if (node < 0) {
                return false;
            }
            view_mark(kit_table_row_area(app.tree, node));
        }
    }
    return true;
}

void browse_open(const char *path)
{
    uint8_t class_index;
    int32_t status;

    if (path_is_folder(path)) {
        if (browse_go(path)) {
            view_focus(app.list);
        }
        return;
    }
    if (!path_exists(path)) {
        ask_say(path_name(path), " is no longer there.", "");
        return;
    }
    Kind kind = kind_of(path, path_name(path), &class_index);
    if (kind == KIND_DATA) {
        ask_say("No program opens ", path_name(path), ".");
        ask_line("Open as Text shows it in the editor.", "", "");
        return;
    }
    status = desk_launch(path, kind == KIND_PROGRAM  ? DESKTOP_AS_PROGRAM
                               : kind == KIND_OBJECT ? DESKTOP_AS_OBJECT
                               : kind == KIND_CLASS  ? DESKTOP_AS_CLASS
                                                     : DESKTOP_AS_TEXT);
    if (kind == KIND_OBJECT && status == KERR_NOT_FOUND) {
        status = desk_launch(path, DESKTOP_AS_TEXT); /* it is not on the desktop, so a text like any other */
    }
    if (status != 0) {
        ask_say("Cannot open ", path_name(path), ".");
        ask_line(status == KERR_NO_SPACE ? "Close a window first." : text_error(status), "", "");
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
