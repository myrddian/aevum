/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The studio's commands: the global menus, the icon toolbar and the one dispatch that both, and the
// keys, reach. Menu items and toolbar buttons carry the same CMD_ numbers.
#define CMD_NEW_PROJECT 1
#define CMD_OPEN_PROJECT 2
#define CMD_SAVE 3
#define CMD_SAVE_ALL 4
#define CMD_CLOSE_TAB 5
#define CMD_QUIT 6
#define CMD_UNDO 10
#define CMD_CUT 11
#define CMD_COPY 12
#define CMD_PASTE 13
#define CMD_SELECT_ALL 14
#define CMD_FIND 15
#define CMD_SPLIT 20
#define CMD_SHOW_TREE 21
#define CMD_SHOW_OUTPUT 22
#define CMD_IMPORT_SPRITE 30
#define CMD_IMPORT_TILES 31
#define CMD_IMPORT_MUSIC 32
#define CMD_CLEAR_MUSIC 33
#define CMD_BUILD 40
#define CMD_RUN 41
#define CMD_HELP 50

// What the status line says while the pointer rests on a toolbar button.
class Hint {
    I32 command;
    const U8 *text;
};

static class Hint hints[] = {
    {CMD_NEW_PROJECT, "Creates a project in /WORK"},
    {CMD_OPEN_PROJECT, "Opens a project from /WORK"},
    {CMD_SAVE, "Saves the source and WORLD.DAT"},
    {CMD_CUT, "Cuts the line or the selection"},
    {CMD_COPY, "Copies the line or the selection"},
    {CMD_PASTE, "Pastes text from the clipboard"},
    {CMD_UNDO, "Undoes the last edit"},
    {CMD_FIND, "Finds text in the source"},
    {CMD_BUILD, "Saves and builds the game"},
    {CMD_RUN, "Saves, builds and plays the game"},
    {CMD_SPLIT, "Shows two documents side by side"}
};

static const U8 *CommandHint(I32 command)
{
    for (I32 i = 0; i < sizeof(hints) / sizeof(hints[0]); i++) {
        if (hints[i].command == command) {
            return hints[i].text;
        }
    }
    return "";
}

static KitObject *Toolbar(KitNotify notify)
{
    KitObject *bar = kit_create("IconBar", notify, NULL, 0);

    kit_iconbar_add(bar, KIT_ICON_NEW, CMD_NEW_PROJECT, "New Project");
    kit_iconbar_add(bar, KIT_ICON_OPEN, CMD_OPEN_PROJECT, "Open Project");
    kit_iconbar_add(bar, KIT_ICON_SAVE, CMD_SAVE, "Save (Ctrl+S)");
    kit_iconbar_separator(bar);
    kit_iconbar_add(bar, KIT_ICON_CUT, CMD_CUT, "Cut (Ctrl+X)");
    kit_iconbar_add(bar, KIT_ICON_COPY, CMD_COPY, "Copy (Ctrl+C)");
    kit_iconbar_add(bar, KIT_ICON_PASTE, CMD_PASTE, "Paste (Ctrl+V)");
    kit_iconbar_add(bar, KIT_ICON_UNDO, CMD_UNDO, "Undo (Ctrl+Z)");
    kit_iconbar_add(bar, KIT_ICON_FIND, CMD_FIND, "Find");
    kit_iconbar_separator(bar);
    kit_iconbar_add(bar, KIT_ICON_BUILD, CMD_BUILD, "Build");
    kit_iconbar_add(bar, KIT_ICON_RUN, CMD_RUN, "Run (F5)");
    kit_iconbar_separator(bar);
    kit_iconbar_add(bar, KIT_ICON_SPLIT, CMD_SPLIT, "Split");
    kit_iconbar_enable(bar, CMD_FIND, false);
    return bar;
}

static U32 Checked(Bool on)
{
    return on ? KIT_MENU_CHECKED : 0;
}

static U0 FileMenu(KitMenu *m)
{
    kit_menu_title(m, "&File");
    kit_menu_item(m, "New Project", "", CMD_NEW_PROJECT, 0);
    kit_menu_item(m, "Open Project", "", CMD_OPEN_PROJECT, 0);
    kit_menu_separator(m);
    kit_menu_item(m, "Save", "Ctrl+S", CMD_SAVE, 0);
    kit_menu_item(m, "Save All", "", CMD_SAVE_ALL, 0);
    kit_menu_item(m, "Close Tab", "", CMD_CLOSE_TAB, 0);
    kit_menu_separator(m);
    kit_menu_item(m, "Quit CREATE", "Ctrl+Q", CMD_QUIT, 0);
}

static U0 EditMenu(KitMenu *m)
{
    kit_menu_title(m, "&Edit");
    kit_menu_item(m, "Undo", "Ctrl+Z", CMD_UNDO, 0);
    kit_menu_separator(m);
    kit_menu_item(m, "Cut", "Ctrl+X", CMD_CUT, 0);
    kit_menu_item(m, "Copy", "Ctrl+C", CMD_COPY, 0);
    kit_menu_item(m, "Paste", "Ctrl+V", CMD_PASTE, 0);
    kit_menu_item(m, "Select All", "Ctrl+A", CMD_SELECT_ALL, 0);
    kit_menu_separator(m);
    kit_menu_item(m, "Find", "", CMD_FIND, KIT_MENU_DISABLED);
}

// The menus show the View toggles' state, so the studio sends them again when one changes.
static U0 MenusSend(KitWindow *kw)
{
    KitMenu *m = kit_menu_begin("Create");

    FileMenu(m);
    EditMenu(m);
    kit_menu_title(m, "&View");
    kit_menu_item(m, "Split", "", CMD_SPLIT, Checked(split_on));
    kit_menu_item(m, "Project Tree", "", CMD_SHOW_TREE, Checked(tree_on));
    kit_menu_item(m, "Output", "", CMD_SHOW_OUTPUT, Checked(output_on));
    kit_menu_title(m, "&Project");
    kit_menu_item(m, "Import Sprite", "", CMD_IMPORT_SPRITE, 0);
    kit_menu_item(m, "Import Tiles", "", CMD_IMPORT_TILES, 0);
    kit_menu_item(m, "Import Music", "", CMD_IMPORT_MUSIC, 0);
    kit_menu_item(m, "Clear Music", "", CMD_CLEAR_MUSIC, 0);
    kit_menu_title(m, "&Build");
    kit_menu_item(m, "Build", "", CMD_BUILD, 0);
    kit_menu_item(m, "Run", "F5", CMD_RUN, 0);
    kit_menu_title(m, "&Help");
    kit_menu_item(m, "CREATE Guide", "", CMD_HELP, 0);
    kit_menu_send(kw, m);
}

// Undo, Cut, Copy, Paste and Select All act on the shown document: the code buffer, or Undo on
// the map. The other views have nothing to edit.
static U0 EditCommand(I32 command)
{
    static const U8 letters[] = "ZXCVA";
    I32 slot = ViewActive();
    I32 kind = slot < 0 ? -1 : docs[slot].kind;

    if (command == CMD_FIND) {
        return;
    }
    if (kind == VIEW_CODE) {
        CodeCtrl(letters[command - CMD_UNDO]);
        code_follow = true;
    } else if (kind == VIEW_MAP && command == CMD_UNDO) {
        UndoMap();
    } else {
        notice = "NOTHING TO EDIT HERE";
    }
}

static U0 CloseTab()
{
    I32 slot = ViewActive();
    if (slot >= 0) {
        ViewClose(slot);
    }
}

// The menus go at once, so that a choice made while the layout is built again is not from a tree
// the desktop has already replaced.
static U0 Toggle(Bool *flag)
{
    *flag = !*flag;
    relayout = true;
    MenusSend(studio);
}

static U0 FileCommand(I32 command)
{
    if (command == CMD_NEW_PROJECT) {
        AskProjectName();
    } else if (command == CMD_OPEN_PROJECT) {
        AskProjectFolder();
    } else if (command == CMD_SAVE || command == CMD_SAVE_ALL) {
        Save();
    } else if (command == CMD_CLOSE_TAB) {
        CloseTab();
    } else if (command == CMD_QUIT) {
        AskQuit(PENDING_QUIT);
    }
}

static U0 ViewCommand(I32 command)
{
    if (command == CMD_SPLIT) {
        ViewSplit();
        relayout = true;
        MenusSend(studio);
    } else if (command == CMD_SHOW_TREE) {
        Toggle(&tree_on);
    } else if (command == CMD_SHOW_OUTPUT) {
        Toggle(&output_on);
    }
}

static U0 ProjectCommand(I32 command)
{
    if (command == CMD_IMPORT_SPRITE) {
        AskImport(1, "Import Sprite");
    } else if (command == CMD_IMPORT_TILES) {
        AskImport(0, "Import Tiles");
    } else if (command == CMD_IMPORT_MUSIC) {
        AskImport(2, "Import Music");
    } else if (command == CMD_CLEAR_MUSIC) {
        Import(3, NULL);
    }
}

// A build runs from the main loop once the status line shows that it has begun.
U0 Command(I32 command)
{
    if (command < CMD_UNDO) {
        FileCommand(command);
    } else if (command < CMD_SPLIT) {
        EditCommand(command);
    } else if (command < CMD_IMPORT_SPRITE) {
        ViewCommand(command);
    } else if (command < CMD_BUILD) {
        ProjectCommand(command);
    } else if (command == CMD_BUILD || command == CMD_RUN) {
        run_pending = command;
        notice = "BUILDING   PLEASE WAIT";
    } else if (command == CMD_HELP) {
        ShowGuide();
    }
    StatusShow(notice);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
