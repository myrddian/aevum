/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

/* The Trash's commands: what trash.c keeps, with the questions about it. */

bool bin_holds(const char *path)
{
    char parent[PATH_MAX];

    if (!path[0] || !path_within(path, path_trash)) {
        return false;
    }
    path_parent(parent, path);
    return path_same(parent, path_trash);
}

static void delete_ask(const char *path, const char *why)
{
    ask_begin(ASK_DELETE, "Delete for good");
    if (why) {
        ask_line(why, "", "");
    }
    ask_line("Delete ", path_name(path), " for good?");
    ask_line("It cannot be put back.", "", "");
    ask_button("Cancel");
    ask_button("Delete");
    ask_show(path, 0);
}

void bin_put(const char *path)
{
    char parent[PATH_MAX];

    if (path_fixed(path)) {
        ask_say(path_name(path), " has to stay where it is.", "");
        return;
    }
    int32_t status = trash_put(path);
    if (status == KERR_INVALID) {
        delete_ask(path, "It cannot go to the Trash, as from another disk.");
        return;
    }
    if (status != 0) {
        ask_say("Cannot move ", path_name(path), " to the Trash.");
        ask_line(text_error(status), "", "");
        return;
    }
    if (path_same(app.clip, path)) {
        app.clip[0] = '\0';
    }
    path_parent(parent, path);
    tree_refresh(&tree, parent);
    if (path_within(folder.path, path)) {
        browse_go(parent); /* the folder shown went */
        return;
    }
    int32_t row = rows_chosen(app.list);
    browse_reload(0);
    if (rows_chosen(app.list) < 0 && folder.count) {
        rows_choose(app.list, row < folder.count ? row : folder.count - 1); /* the next one, for the keys */
    }
}

/* Puts path back where it came from, as name when that is not null. */
void bin_back(const char *path, const char *name)
{
    char from[PATH_MAX];
    char dir[PATH_MAX];

    if (!trash_origin(path_name(path), from)) {
        ask_say("Where ", path_name(path), " came from is not known.");
        ask_line("Cut it and paste it where it belongs.", "", "");
        return;
    }
    path_parent(dir, from);
    memset(&work, 0, sizeof(work));
    work.op = WORK_MOVE;
    strcpy(work.from, path);
    if (!path_is_folder(dir)) {
        ask_say("The folder it came from is gone:", "", "");
        ask_line(dir, "", "");
    } else if (path_protected(dir) || !path_join(work.to, dir, name ? name : path_name(from))) {
        ask_say("Cannot put ", path_name(path), " back.");
    } else if (path_exists(work.to)) {
        ask_begin(ASK_BACK, "Put Back");
        ask_line("There is already a ", path_name(work.to), " there.");
        ask_line("Put it back as:", "", "");
        ask_field(path_name(work.to));
        ask_button("Cancel");
        ask_button("Put Back");
        ask_show(path, 1);
    } else {
        edit_start();
    }
}

void bin_delete(const char *path)
{
    delete_ask(path, 0);
}

void bin_empty(void)
{
    char count[24] = "";
    int32_t n = trash_count();

    text_number(count, sizeof(count), (uint32_t)n);
    text_add(count, sizeof(count), n == 1 ? " item" : " items");
    ask_begin(ASK_EMPTY, "Empty Trash");
    ask_line("Delete the ", count, " in the Trash for good?");
    ask_line("They cannot be put back.", "", "");
    ask_button("Cancel");
    ask_button("Empty Trash");
    ask_show(path_trash, 0);
}

void bin_answer(AskKind kind, const char *path)
{
    memset(&work, 0, sizeof(work));
    work.op = kind == ASK_EMPTY ? WORK_EMPTY : WORK_DELETE;
    strcpy(work.from, path);
    edit_start();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
