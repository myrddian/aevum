/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <string.h>

#include "kit.h"
#include "protocol.h"

/* The menu bar probe (tests/integration/gui/menus.py): a toolkit window whose tree names the
 * application Probe, with File and Edit menus. It prints MENU and the command of each menu event,
 * CHAR and the code of each character, and KEY, the code and 1 or 0 for each key press or release,
 * that reach its root. Characters typed on its console drive it: n sends a second tree, e enables
 * the disabled item, c asks the class registry (GUI_CLASSES) for its list, printing on one line
 * CLASS, each name, version, where and PASS or FAIL as kit_create makes that class or not, then
 * CLASSES and the count, t opens a text pane running SHELL, a window with no menus, and q quits. First it sends malformed trees
 * straight to the desktop, a registry request in a short range and a status request with a payload,
 * each of which must be refused with KERR_INVALID. Each placement of its root prints PLACE and the window's width and height
 * (tests/integration/gui/term_tile.py). Started with now it ends at once, with exit after 0.5 s and
 * with late after 30 s, opening no window; now and exit print NOWINDOW and the mode first. Started
 * with smooth it draws "AAAA" white on black in the smooth font at (8, 40), and draws it again every
 * 50 turns, 5 times, so that lists come after the desktop has given its window a texture; then it
 * prints SMOOTH DONE. Started with bare it sends no tree, so the bar shows the Desktop menu over its
 * window, and it keeps its window through the close request, printing CLOSE ASKED, until q. */

#define CMD_NEW 1
#define CMD_SAVE 2
#define CMD_QUIT 3
#define CMD_UNDO 4
#define CMD_LOCKED 5
#define CMD_OPEN 6
#define CMD_REVERT 7

static bool bare;

static bool logger_event(KitObject *self, const KitEvent *e)
{
    (void)self;
    if (e->kind == KIT_EV_CLOSE && bare) {
        Print("CLOSE ASKED\n");
        return true;
    }
    if (e->kind == KIT_EV_MENU) {
        Print("MENU %u\n", e->code);
    } else if (e->kind == KIT_EV_CHAR) {
        Print("CHAR %u\n", e->code);
    } else if (e->kind == KIT_EV_KEY) {
        Print("KEY %u %d\n", e->code, e->pressed ? 1 : 0);
    }
    return false;
}

static bool smooth;

static void logger_draw(KitObject *self, KitCanvas *canvas)
{
    if (smooth) {
        kit_text_styled(canvas, self->area.x + 8, self->area.y + 40, "AAAA", 4, 15, 0, true);
    }
}

static void logger_place(KitObject *self, KitRect area)
{
    (void)self;
    Print("PLACE %d %d\n", area.w, area.h);
}

static const KitClassTable logger_class = {KIT_OBJECT_V1, "MenuLogger", sizeof(KitObject), 0, 0, 0, logger_place,
                                           logger_draw, logger_event, 0, 0};

/* Tree 1 has New, Save and Quit in File. Tree 2 has Open and Revert where New and Save were. */
static void send_tree(KitWindow *kw, int32_t version)
{
    KitMenu *m = kit_menu_begin("Probe");

    kit_menu_title(m, "&File");
    if (version == 1) {
        kit_menu_item(m, "New", "", CMD_NEW, 0);
        kit_menu_item(m, "Save", "Ctrl+S", CMD_SAVE, 0);
    } else {
        kit_menu_item(m, "Open", "", CMD_OPEN, 0);
        kit_menu_item(m, "Revert", "", CMD_REVERT, 0);
    }
    kit_menu_separator(m);
    kit_menu_item(m, "Quit", "Ctrl+Q", CMD_QUIT, 0);
    kit_menu_title(m, "&Edit");
    kit_menu_item(m, "Undo", "Ctrl+Z", CMD_UNDO, KIT_MENU_CHECKED);
    kit_menu_item(m, "Locked", "", CMD_LOCKED, KIT_MENU_DISABLED);
    Print("TREE %d %d\n", version, kit_menu_send(kw, m));
}

/* A tree of two records, a title and an item, that bad() spoils in one way. */
typedef struct {
    uint32_t count;
    GuiMenuItem items[2];
} Pair;

/* Sends count records from items in a range of size bytes, or with alias set names the window's own
 * images as the range. */
static int32_t send_raw(KitWindow *kw, const Pair *tree, uint32_t size, bool alias)
{
    GuiWindow *w = kit_window_gui(kw);
    GuiMenuSet set;
    KMessage msg;
    uint32_t bytes = size > sizeof *tree ? size : sizeof *tree;
    int32_t handle = alias ? w->handle : ShmCreate(bytes);
    uint8_t *base = alias || handle < 0 ? 0 : ShmMap(handle, 0, bytes);
    int32_t result;

    if (base) {
        memset(base, 0, bytes);
        memcpy(base, tree, sizeof *tree);
    }
    set.window = w->handle;
    set.tree.handle = handle;
    set.tree.offset = 0;
    set.tree.size = size;
    memset(&msg, 0, sizeof msg);
    msg.type = GUI_MENU_SET;
    msg.size = sizeof set;
    memcpy(msg.data, &set, sizeof set);
    result = MsgSend(w->service, &msg, &msg);
    if (!alias && handle > 0) {
        ShmClose(handle);
    }
    return result < 0 ? result : (int32_t)msg.type;
}

static void bad(KitWindow *kw, const char *name, int32_t spoil)
{
    Pair tree;
    uint32_t size = 4 + 2 * sizeof(GuiMenuItem);

    memset(&tree, 0, sizeof tree);
    tree.count = 2;
    strcpy(tree.items[0].label, "&File");
    tree.items[1].depth = 1;
    strcpy(tree.items[1].label, "New");
    if (spoil == 0) {
        tree.items[1].depth = 2;
    } else if (spoil == 1) {
        tree.items[0].depth = 1;
    } else if (spoil == 2) {
        memset(tree.items[1].label, 'A', GUI_MENU_LABEL);
    } else if (spoil == 3) {
        memset(tree.items[1].key, 'K', GUI_MENU_KEY);
    } else if (spoil == 4) {
        tree.items[1].depth = 0;
        tree.items[1].flags = GUI_MENU_APP;
    } else if (spoil == 5) {
        tree.items[1].flags = 16;
    } else if (spoil == 6) {
        tree.count = GUI_MENU_MAX + 1;
        size = 4 + (GUI_MENU_MAX + 1) * sizeof(GuiMenuItem);
    } else if (spoil == 7) {
        size -= sizeof(GuiMenuItem);
    } else if (spoil == 8) {
        tree.items[0].label[0] = 0;
    }
    int32_t result = send_raw(kw, &tree, size, spoil == 9);
    Print("%s %s %d\n", result == KERR_INVALID ? "PASS" : "FAIL", name, result);
}

static void check_invalid(KitWindow *kw)
{
    static const char *const names[] = {"bad_depth", "item_before_title", "label_unterminated",
                                        "key_unterminated", "app_not_first", "unknown_flag", "count_129",
                                        "size_mismatch", "empty_title", "alias_window"};

    for (int32_t i = 0; i < 10; i++) {
        bad(kw, names[i], i);
    }
}

/* Asks for the class registry in a range of size bytes. Returns the reply's count or error. */
static int32_t ask_classes(KitWindow *kw, uint32_t size, bool print)
{
    GuiWindow *w = kit_window_gui(kw);
    uint32_t bytes = GUI_CLASS_MAX * sizeof(GuiClass);
    int32_t handle = ShmCreate(bytes);
    GuiClass *list = handle > 0 ? ShmMap(handle, 0, bytes) : 0;
    KSharedRange range;
    KMessage msg;
    int32_t result;

    if (!list) {
        return -1;
    }
    range.handle = handle;
    range.offset = 0;
    range.size = size;
    memset(&msg, 0, sizeof msg);
    msg.type = GUI_CLASSES;
    msg.size = sizeof range;
    memcpy(msg.data, &range, sizeof range);
    result = MsgSend(w->service, &msg, &msg);
    result = result < 0 ? result : (int32_t)msg.type;
    for (int32_t i = 0; print && i < result && i < GUI_CLASS_MAX; i++) {
        KitObject *made = kit_create(list[i].name, 0, 0, 0);
        Print("CLASS %s %u %u %s\n", list[i].name, list[i].version, list[i].where, made ? "PASS" : "FAIL");
        if (made) {
            kit_destroy(made);
        }
    }
    ShmClose(handle);
    return result;
}

static void check_classes(KitWindow *kw)
{
    int32_t short_range = ask_classes(kw, sizeof(GuiClass), false);

    Print("%s classes_short %d\n", short_range == KERR_INVALID ? "PASS" : "FAIL", short_range);
}

/* The desktop's status takes no payload, and answers one that has none. */
static void check_status(KitWindow *kw)
{
    KMessage msg;
    int32_t refused;

    memset(&msg, 0, sizeof msg);
    msg.type = GUI_STATUS_GET;
    msg.size = 4;
    refused = MsgSend(kit_window_gui(kw)->service, &msg, &msg);
    refused = refused < 0 ? refused : (int32_t)msg.type;
    memset(&msg, 0, sizeof msg);
    msg.type = GUI_STATUS_GET;
    bool answered = MsgSend(kit_window_gui(kw)->service, &msg, &msg) == 0 && msg.type == 0 &&
                    msg.size == sizeof(GuiStatus);
    Print("%s status_payload %d\n", refused == KERR_INVALID && answered ? "PASS" : "FAIL", refused);
}

int main(int argc, char **argv)
{
    KitWindow *kw;
    bool running = true;

    if (argc > 1 && (strcmp(argv[1], "now") == 0 || strcmp(argv[1], "exit") == 0)) {
        Print("NOWINDOW %s\n", argv[1]);
        if (argv[1][0] == 'e') {
            TaskSleep(500);
        }
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "late") == 0) {
        TaskSleep(30000);
        return 0;
    }

    smooth = argc > 1 && strcmp(argv[1], "smooth") == 0;
    bare = argc > 1 && strcmp(argv[1], "bare") == 0;
    kit_register(&logger_class);
    kw = kit_window_open("Probe window", 320, 208, 320, 208);
    if (!kw) {
        Print("FAIL open\n");
        return 1;
    }
    kit_window_root(kw, kit_create("MenuLogger", 0, 0, 0));
    if (!bare) {
        check_invalid(kw);
        check_classes(kw);
        check_status(kw);
        send_tree(kw, 1);
    }
    Print("READY\n");
    for (int32_t turn = 1; running && kit_window_step(kw) == 0; turn++) {
        if (smooth && turn % 50 == 0 && turn <= 250) {
            kit_window_damage(kw, (KitRect){8, 40, 32, 16});
            if (turn == 250) {
                Print("SMOOTH DONE\n");
            }
        }
        while (KeyAvail()) {
            int32_t c = GetChar();
            if (c == 'n') {
                send_tree(kw, 2);
            } else if (c == 'c') {
                Print("CLASSES %d\n", ask_classes(kw, GUI_CLASS_MAX * sizeof(GuiClass), true));
            } else if (c == 'e') {
                kit_menu_enable(kw, CMD_LOCKED, true);
                Print("ENABLED\n");
            } else if (c == 't') {
                Print("PANE %d\n", gui_console_open(0, "/BIN/SHELL", 0));
            } else if (c == 'q') {
                running = false;
            }
        }
        TaskSleep(10);
    }
    kit_window_close(kw);
    Print("DONE\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
