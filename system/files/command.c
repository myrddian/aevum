/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

void command_chosen(char *out)
{
    const Entry *e = folder_at(&folder, rows_chosen(app.list));

    out[0] = '\0';
    if (app.focus == app.tree) {
        strcpy(out, folder.path); /* the tree's folder is the one shown, as nothing waits: see catch_up */
    } else if (e && !path_join(out, folder.path, e->name)) {
        out[0] = '\0';
    }
}

void command_add(Command command, int32_t value, int32_t x, int32_t y)
{
    if (app.act_count < ACTS_MAX && command != CMD_NONE) {
        Act *a = &app.acts[app.act_count++];
        a->command = command;
        a->value = value;
        a->x = x;
        a->y = y;
        command_chosen(a->path);
    }
}

static void rename_ask(const char *path)
{
    ask_begin(ASK_RENAME, "Rename");
    ask_line("New name for ", path_name(path), ":");
    ask_field(path_name(path));
    ask_button("Cancel");
    ask_button("Rename");
    ask_show(path, 1);
}

static void new_folder_ask(void)
{
    ask_begin(ASK_NEW, "New Folder");
    ask_line("Name of the new folder:", "", "");
    ask_field("");
    ask_button("Cancel");
    ask_button("Create");
    ask_show(folder.path, 1);
}

static void properties(const char *path)
{
    const char *shown = path[0] ? path : folder.path;
    uint8_t class_index;

    if (kind_of(shown, path_name(shown), &class_index) != KIND_OBJECT ||
        desk_launch(shown, DESKTOP_AS_PROPERTIES) != 0) {
        ask_card(shown);
    }
}

/* What the menus have, by mouse or key. */
static void run_menu(const Act *a)
{
    switch (a->command) {
    case CMD_OPEN:
        browse_open(a->path);
        break;
    case CMD_OPEN_TEXT:
        if (!path_is_folder(a->path)) {
            int32_t status = desk_launch(a->path, DESKTOP_AS_TEXT);
            if (status != 0) {
                ask_say("Cannot open ", path_name(a->path), ".");
                ask_line(status == KERR_NO_SPACE ? "Close a window first." : text_error(status), "", "");
            }
        }
        break;
    case CMD_NEW_FOLDER:
        new_folder_ask();
        break;
    case CMD_RENAME:
        rename_ask(a->path);
        break;
    case CMD_PROPERTIES:
        properties(a->path);
        break;
    case CMD_TRASH:
        bin_put(a->path);
        break;
    case CMD_PUT_BACK:
        bin_back(a->path, 0);
        break;
    case CMD_DELETE:
        bin_delete(a->path);
        break;
    case CMD_EMPTY:
        bin_empty();
        break;
    case CMD_CLOSE:
        app.closing = true;
        break;
    case CMD_CUT:
    case CMD_COPY:
        strcpy(app.clip, a->path);
        app.clip_cut = a->command == CMD_CUT;
        view_mark(app.list->area);
        break;
    case CMD_PASTE:
        edit_transfer(app.clip_cut ? WORK_MOVE : WORK_COPY, app.clip, folder.path, app.clip_cut);
        break;
    default:
        break;
    }
}

static void run(const Act *a)
{
    switch (a->command) {
    case CMD_BACK:
    case CMD_FORWARD:
        browse_step(a->command == CMD_BACK ? -1 : 1);
        break;
    case CMD_UP:
        browse_up();
        break;
    case CMD_BY_NAME:
    case CMD_BY_KIND:
    case CMD_BY_SIZE:
        browse_sort((Sort)(a->command - CMD_BY_NAME));
        break;
    case CMD_STOP:
        work.cancel = true;
        break;
    case CMD_TYPED:
        browse_typed();
        break;
    case CMD_WALK:
        browse_walk(a->value);
        break;
    case CMD_TOGGLE:
        browse_toggle(a->value);
        break;
    case CMD_CONTEXT:
        menus_popup(a);
        break;
    case CMD_DROP:
        drag_drop(app.drag);
        break;
    case CMD_WHERE:
        browse_where();
        break;
    default:
        run_menu(a);
        break;
    }
}

void command_run(void)
{
    for (int32_t i = 0; i < app.act_count; i++) {
        Act *a = &app.acts[i];
        if (ask_up() && a->command != CMD_WHERE) {
            break; /* it waits for an answer, which the rest was not given for */
        }
        menus_settle();
        if (menus_on(a->command)) {
            run(a);
        }
    }
    app.act_count = 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
