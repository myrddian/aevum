/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

/* The menus and what is on in them. One table says what each command needs, for the bar at the top of
 * the screen, the toolbar and the menu of a right press alike. */

typedef struct {
    Command command;
    const char *title; /* a menu of the bar begins here, or null */
    const char *label; /* or null for a rule */
    const char *key;
} Item;

static const Item bar[] = {{CMD_OPEN, "&File", "Open", "Return"},
                           {CMD_OPEN_TEXT, 0, "Open as Text", 0},
                           {CMD_NONE, 0, 0, 0},
                           {CMD_NEW_FOLDER, 0, "New Folder...", 0},
                           {CMD_RENAME, 0, "Rename...", "F2"},
                           {CMD_PROPERTIES, 0, "Properties...", 0},
                           {CMD_NONE, 0, 0, 0},
                           {CMD_TRASH, 0, "Move to Trash", "Delete"},
                           {CMD_PUT_BACK, 0, "Put Back", 0},
                           {CMD_DELETE, 0, "Delete for Good...", 0},
                           {CMD_EMPTY, 0, "Empty Trash...", 0},
                           {CMD_NONE, 0, 0, 0},
                           {CMD_CLOSE, 0, "Close", 0},
                           {CMD_CUT, "&Edit", "Cut", "Ctrl+X"},
                           {CMD_COPY, 0, "Copy", "Ctrl+C"},
                           {CMD_PASTE, 0, "Paste", "Ctrl+V"},
                           {CMD_BACK, "&View", "Back", 0},
                           {CMD_FORWARD, 0, "Forward", 0},
                           {CMD_UP, 0, "Up", "Backspace"},
                           {CMD_NONE, 0, 0, 0},
                           {CMD_BY_NAME, 0, "By Name", 0},
                           {CMD_BY_KIND, 0, "By Kind", 0},
                           {CMD_BY_SIZE, 0, "By Size", 0}};

#define ITEMS (sizeof(bar) / sizeof(bar[0]))

/* Whether command can be done on path, the one chosen or an empty text. */
static bool can(Command command, const char *path)
{
    bool some = path[0] != '\0';
    bool idle = !edit_busy();
    bool here = !path_protected(folder.path) && !path_within(folder.path, path_trash);
    bool trashed = bin_holds(path);

    switch (command) {
    case CMD_OPEN:
    case CMD_OPEN_TEXT:
    case CMD_COPY:
        return some && !(command == CMD_COPY && (strcmp(path, "/") == 0 || path_same(path, path_trash)));
    case CMD_RENAME:
    case CMD_TRASH:
        return some && idle && !path_fixed(path) && !path_within(path, path_trash);
    case CMD_CUT:
        return some && idle && !path_fixed(path);
    case CMD_PASTE:
        return app.clip[0] && idle && here;
    case CMD_NEW_FOLDER:
        return idle && here;
    case CMD_PUT_BACK:
    case CMD_DELETE:
        return idle && trashed;
    case CMD_EMPTY:
        return idle && tree.trashed > 0;
    case CMD_BACK:
        return app.history_at > 0;
    case CMD_FORWARD:
        return app.history_at + 1 < app.history_count;
    case CMD_UP:
        return strcmp(folder.path, "/") != 0;
    default:
        return true;
    }
}

bool menus_on(Command command)
{
    return command >= CMD_MENU_END || (app.enabled >> command & 1u);
}

static void send(void)
{
    KitMenu *m = kit_menu_begin("Files");

    for (uint32_t i = 0; i < ITEMS; i++) {
        const Item *item = &bar[i];
        uint32_t flags = menus_on(item->command) ? 0 : KIT_MENU_DISABLED;
        if (item->title) {
            kit_menu_title(m, item->title);
        }
        if (item->label) {
            flags |= item->command == (Command)(CMD_BY_NAME + folder.sort) ? KIT_MENU_CHECKED : 0;
            kit_menu_item(m, item->label, item->key, item->command, flags);
        } else {
            kit_menu_separator(m);
        }
    }
    kit_menu_send(app.window, m);
}

static int32_t menus_due; /* the turns until the menus go to the desktop, or 0 */

void menus_settle(void)
{
    static uint32_t sent;
    static Sort sorted;
    static const Command buttons[] = {CMD_BACK, CMD_FORWARD, CMD_UP, CMD_NEW_FOLDER,
                                      CMD_CUT,  CMD_COPY,    CMD_PASTE, CMD_TRASH};
    char path[PATH_MAX];
    uint32_t now = 0;

    command_chosen(path);
    for (int32_t i = 1; i < CMD_MENU_END; i++) {
        now |= (uint32_t)can((Command)i, path) << i;
    }
    app.enabled = now;
    if (now == sent && sorted == folder.sort) {
        return;
    }
    for (uint32_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++) {
        if (!sent || ((now ^ sent) >> buttons[i] & 1u)) {
            kit_iconbar_enable(app.bar, buttons[i], menus_on(buttons[i]));
            view_mark(app.bar->area);
        }
    }
    sent = now;
    sorted = folder.sort;
    menus_due = 2;
}

/* The desktop takes a while over a new menu tree, so it goes once the keys pause, after what they changed
 * is drawn: a turn later than the last change. */
void menus_send(void)
{
    if (menus_due && --menus_due == 0) {
        send();
    }
}

static void popup_done(KitObject *popup, uint32_t what, int32_t command, void *owner)
{
    (void)popup;
    (void)owner;
    app.popup_done = true;
    if (what == KIT_ACTIVATED) {
        command_add((Command)command, 0, 0, 0);
    }
}

/* The menu of what a right press chose: something in the Trash, a file or a folder, or the empty part
 * of the list. */
void menus_popup(const Act *act)
{
    static const KitPopupItem rule = {"", KIT_ICON_NONE, CMD_NONE, false};
    static const KitPopupItem file[] = {{"Open", KIT_ICON_OPEN, CMD_OPEN},
                                        {"Open as Text", KIT_ICON_NONE, CMD_OPEN_TEXT},
                                        {""},
                                        {"Cut", KIT_ICON_CUT, CMD_CUT},
                                        {"Copy", KIT_ICON_COPY, CMD_COPY},
                                        {"Rename...", KIT_ICON_NONE, CMD_RENAME},
                                        {""},
                                        {"Move to Trash", KIT_ICON_TRASH, CMD_TRASH},
                                        {""},
                                        {"Properties...", KIT_ICON_GEAR, CMD_PROPERTIES}};
    static const KitPopupItem empty[] = {{"New Folder...", KIT_ICON_FOLDER, CMD_NEW_FOLDER},
                                         {"Paste", KIT_ICON_PASTE, CMD_PASTE},
                                         {""},
                                         {"Properties...", KIT_ICON_GEAR, CMD_PROPERTIES}};
    static const KitPopupItem trashed[] = {{"Put Back", KIT_ICON_UNDO, CMD_PUT_BACK},
                                           {"Delete for Good...", KIT_ICON_NONE, CMD_DELETE},
                                           {""},
                                           {"Properties...", KIT_ICON_GEAR, CMD_PROPERTIES}};
    static const KitPopupItem trash[] = {{"Empty Trash...", KIT_ICON_TRASH, CMD_EMPTY},
                                         {""},
                                         {"Properties...", KIT_ICON_GEAR, CMD_PROPERTIES}};
    KitPopupItem items[KIT_POPUP_MAX];
    const KitPopupItem *from = file;
    int32_t count = sizeof(file) / sizeof(file[0]);
    int32_t n = 0;

    if (bin_holds(act->path)) {
        from = trashed;
        count = sizeof(trashed) / sizeof(trashed[0]);
    } else if (path_same(act->path, path_trash) || (!act->path[0] && path_same(folder.path, path_trash))) {
        from = trash;
        count = sizeof(trash) / sizeof(trash[0]);
    } else if (!act->path[0]) {
        from = empty;
        count = sizeof(empty) / sizeof(empty[0]);
    }
    bool is_folder = act->path[0] && path_is_folder(act->path);
    for (int32_t i = 0; i < count; i++) {
        if (from[i].command == CMD_OPEN_TEXT && is_folder) {
            continue;
        }
        items[n] = from[i].label[0] ? from[i] : rule;
        items[n].disabled = items[n].label[0] && !can((Command)items[n].command, act->path);
        n++;
    }
    app.popup = kit_popup_open(app.window, items, n, act->x, act->y, popup_done, 0);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
