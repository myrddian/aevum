/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

/* The commands that change the disk, but for the Trash's. Copies, moves and deletions go to work.c's
 * thread, one at a time, and edit_check says how each ended. */

static bool followed; /* work was started and its end is still to be told */

bool edit_busy(void)
{
    return followed;
}

static void refuse(const char *a, const char *b, const char *c, const char *why)
{
    ask_say(a, b, c);
    ask_line(why, "", "");
}

void edit_new_folder(const char *name)
{
    char path[PATH_MAX];
    int32_t status = path_join(path, folder.path, name) ? DirMake(path) : KERR_INVALID;

    if (status != 0) {
        refuse("Cannot make ", name, ".", text_error(status));
        return;
    }
    browse_reload(name);
    view_focus(app.list);
}

void edit_rename(const char *path, const char *name)
{
    char parent[PATH_MAX];
    char to[PATH_MAX];

    path_parent(parent, path);
    int32_t status = path_join(to, parent, name) ? FileRename(path, to) : KERR_INVALID;
    if (status != 0) {
        refuse("Cannot rename ", path_name(path), ".", text_error(status));
        return;
    }
    if (path_same(app.clip, path)) {
        strcpy(app.clip, to);
    }
    if (path_same(folder.path, path)) { /* chosen in the tree */
        tree_refresh(&tree, parent);
        browse_go(to);
    } else {
        browse_reload(name);
    }
}

void edit_start(void)
{
    int32_t status = work_start();

    if (status != 0) {
        refuse("Cannot begin.", "", "", text_error(status));
        return;
    }
    followed = true;
    view_mark(app.view->area);
}

static void ask_taken(void)
{
    bool folders = path_is_folder(work.to) || path_is_folder(work.from);

    ask_begin(ASK_TAKEN, "The name is taken");
    ask_line("There is already a ", path_name(work.to), " here.");
    ask_button("Cancel");
    ask_button("Keep Both");
    if (!folders) {
        ask_button("Replace");
    }
    ask_show(work.to, 1);
}

void edit_taken(int32_t answer)
{
    char dir[PATH_MAX];
    char name[NAME_MAX];

    work.replace = answer == 2;
    if (answer == 1) {
        path_parent(dir, work.to);
        strcpy(name, path_name(work.to));
        if (!path_free_name(work.to, dir, name)) {
            refuse("Cannot keep both.", "", "", text_error(KERR_INVALID));
            return;
        }
    }
    edit_start();
}

void edit_transfer(WorkOp op, const char *from, const char *dir, bool cut)
{
    char parent[PATH_MAX];
    const char *name = path_name(from);
    const char *verb = op == WORK_COPY ? "Cannot copy " : "Cannot move ";

    path_parent(parent, from);
    if (!path_exists(from)) {
        refuse(verb, name, ".", "It is no longer there.");
        app.clip[0] = '\0';
    } else if (op == WORK_MOVE && path_fixed(from)) {
        refuse(verb, name, ".", "It has to stay where it is.");
    } else if (path_protected(dir)) {
        refuse(verb, name, " there.", "The system's folders are not changed here.");
    } else if (path_within(dir, from)) {
        refuse(verb, name, ".", "A folder cannot go into itself.");
    } else if (op == WORK_MOVE && path_same(parent, dir)) {
        refuse(name, " is already here.", "", "");
    } else {
        memset(&work, 0, sizeof(work));
        work.op = op;
        work.cut = cut;
        strcpy(work.from, from);
        if (!path_join(work.to, dir, name)) {
            refuse(verb, name, ".", text_error(KERR_INVALID));
        } else if (path_same(parent, dir)) {
            edit_taken(1); /* a copy beside its original */
        } else if (path_exists(work.to)) {
            ask_taken();
        } else {
            edit_start();
        }
    }
}

void edit_status(char *out, size_t max)
{
    static const char *const doing[] = {"Copying ", "Moving ", "Deleting ", "Emptying Trash"};

    text_add(out, max, work.cancel ? "Stopping " : doing[work.op]);
    text_add(out, max, work.op == WORK_EMPTY ? "" : path_name(work.from));
    text_add(out, max, "   ");
    if (work.bytes) {
        text_number(out, max, work.bytes / 1024);
        text_add(out, max, " KB");
    } else if (work.files) {
        text_number(out, max, work.files);
        text_add(out, max, work.files == 1 ? " item" : " items");
    }
}

/* Says what went wrong. A cancelled copy needs no word, as nothing changed. */
static void tell(int32_t status)
{
    static const char *const cannot[] = {"Cannot copy ", "Cannot move ", "Cannot delete all of ",
                                         "Cannot empty the Trash"};
    bool removes = work.op == WORK_DELETE || work.op == WORK_EMPTY;

    if (status == 0 || (status == WORK_CANCELLED && !removes)) {
        return;
    }
    refuse(cannot[work.op], work.op == WORK_EMPTY ? "" : path_name(work.from), ".",
           status == WORK_CANCELLED ? "It was stopped. What was deleted is gone." : text_error(status));
}

/* The tree's folders at both ends, and the list, follow what was done. */
static void follow(int32_t status)
{
    char from[PATH_MAX];
    char to[PATH_MAX];
    bool chosen = status == 0 && (work.op == WORK_COPY || work.op == WORK_MOVE);

    path_parent(from, work.from);
    path_parent(to, work.to);
    tree_refresh(&tree, from);
    if (chosen) {
        tree_refresh(&tree, to);
    }
    if (chosen && path_same(folder.path, work.from)) {
        browse_go(work.to); /* the folder shown is the one that moved */
        return;
    }
    browse_reload(chosen && path_same(folder.path, to) ? path_name(work.to) : 0);
}

void edit_check(void)
{
    if (!followed || work.running) {
        return;
    }
    int32_t status = work.status;
    followed = false;
    if (status == 0 && (work.op == WORK_MOVE || work.op == WORK_DELETE) && bin_holds(work.from)) {
        trash_forget(path_name(work.from));
    }
    if (status == 0 && work.cut) {
        app.clip[0] = '\0';
        app.clip_cut = false;
    }
    follow(status);
    tell(status);
    view_mark(app.view->area);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
