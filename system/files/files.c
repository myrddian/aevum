/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

/* FILES [PATH]: the file explorer. The desktop starts it and keeps one, which it asks to show another
 * folder when Files or a folder's icon is opened again (system/gui/files_ipc.HC).
 *
 * A turn handles the window's events, which only note commands, then does those, and then looks at a few
 * more entries. Copying and deleting run on a thread of their own (work.c), so no turn is long. */

#define TURN_MS 20 /* the sleep between turns when there is nothing to do */
#define BUSY_MS 5

App app;

static void turn(void)
{
    static uint32_t second;
    static bool more = true;
    bool busy = more || app.act_count || app.popup_done || edit_busy() || ask_up();

    if (app.popup_done) {
        kit_destroy(app.popup);
        app.popup = 0;
        app.popup_done = false;
    }
    ask_check();
    command_run();
    edit_check();
    more = browse_look();
    if (TimeMs() / 1000u != second) {
        second = TimeMs() / 1000u;
        busy = true;
        if (!ask_up() && !app.dragging && !edit_busy()) {
            browse_where();
            browse_check();
        }
    }
    if (busy) { /* what an event changed, the view has shown */
        menus_settle();
        view_status();
    }
    menus_send();
    /* What this turn marked is drawn by the next step. */
    TaskSleep(more || kit_window_owed(app.window) ? BUSY_MS : TURN_MS);
}

/* Where to begin: the argument, else where the desktop says, else the top of the disk. */
static void begin(const char *argument)
{
    static DesktopFile f;

    if (desk_where(&f) == 0) {
        app.request = f.how;
        strcpy(path_home, f.home);
        path_join(path_trash, path_home, "TRASH");
    }
    kinds_load();
    tree_start(&tree);
    tree.trashed = trash_count();
    if (argument && strlen(argument) < PATH_MAX) {
        strcpy(f.path, argument);
    }
    path_clean(f.path);
    kit_set(app.where, KIT_PROP_TEXT, &(KitValue){KIT_VALUE_TEXT, 0, f.path, 0});
    if (!browse_go(f.path)) {
        browse_go("/");
    }
    view_focus(app.list);
}

int main(int argc, char **argv)
{
    if (argc > 2 || (argc == 2 && argv[1][0] != '/')) {
        Print("usage: files [FOLDER]\nFOLDER begins with a slash. See HELP FILES.\n");
        return 1;
    }
    KitObject *view = view_create();
    if (!view) {
        Print("FILES: out of memory.\n");
        return 1;
    }
    app.window = kit_window_open("Files", FILES_W, FILES_H, FILES_MIN_W, FILES_MIN_H);
    if (!app.window) {
        Print("FILES: cannot open its window, error %d.\n", kit_window_open_status());
        return 1;
    }
    kit_window_root(app.window, view);
    begin(argc == 2 ? argv[1] : 0);
    while (!app.closing && kit_window_step(app.window) == 0) {
        turn();
    }
    /* What a closed window can no longer show does not go on: an unfinished copy is taken away. */
    while (work.running) {
        work.cancel = true;
        TaskSleep(BUSY_MS);
    }
    kit_window_close(app.window);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
