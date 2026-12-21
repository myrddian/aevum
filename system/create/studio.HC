/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

// The studio's window and layout: a column of the icon toolbar, the body and the status line. The
// body is the project tree beside the documents, which sit over the Output pane. The layout is
// made from the studio's state, so a View toggle or a split builds it again, from the main loop,
// never from inside an event the old objects are still handling.
#define STUDIO_W 1024
#define STUDIO_H 688
#define STUDIO_MIN_W 640
#define STUDIO_MIN_H 400
#define TOOLBAR_H 28
#define STATUS_H 16
#define DIVIDER 4

// The root: it takes the menu commands and the studio's keys, and passes the rest to the body.
class Studio {
    KitObject base;
    KitObject *body;
};

static KitObject *status, *log_list, *tree, *middle, *docs_area, *docs_split, *frame;
static Bool tree_on = true, output_on = true, relayout, quitting, control_down;
static I32 run_pending, tree_share = 200, output_share = 780;

static U0 StudioDamage()
{
    GuiWindow *gui = kit_window_gui(studio);
    KitRect all;

    all.x = 0;
    all.y = 0;
    all.w = gui->width;
    all.h = gui->height;
    kit_window_damage(studio, all);
}

static U0 StatusShow(const U8 *text)
{
    if (status) {
        kit_status_text(status, text);
    }
}

#include "mapview.HC"
#include "prompts.HC"
#include "commands.HC"
#include "artview.HC"

// Ctrl and a letter, by HID code, as a command, or 0.
static I32 ControlCommand(U32 code)
{
    switch (code) {
    case 22:
        return CMD_SAVE;
    case 29:
        return CMD_UNDO;
    case 27:
        return CMD_CUT;
    case 6:
        return CMD_COPY;
    case 25:
        return CMD_PASTE;
    case 4:
        return CMD_SELECT_ALL;
    case 20:
        return CMD_QUIT;
    }
    return 0;
}

// F5 runs, Ctrl+S saves and Ctrl+Q quits, in every theme: under WORK there is no global bar to
// choose Quit from. Escape is the running game's, never the studio's.
static Bool StudioKey(const KitEvent *e)
{
    I32 command = 0;

    if (e->code == 224 || e->code == 228) {
        control_down = e->pressed;
        return false;
    }
    if (!e->pressed) {
        return false;
    }
    if (e->code == 62) {
        command = CMD_RUN;
    } else if (control_down) {
        command = ControlCommand(e->code);
    }
    if (command) {
        Command(command);
    }
    return command != 0;
}

// The status line reports the caret while the code is the active document.
static U0 StudioWhereText(U8 *where)
{
    KitValue line;
    I32 slot = ViewActive();
    where[0] = 0;
    Bool code = slot >= 0 && docs[slot].kind == VIEW_CODE && code_view;
    if (code && !kit_get(code_view, KIT_PROP_VALUE, &line)) {
        CodeWhere(line.number, where);
    }
}

static U0 StudioWhere()
{
    U8 where[24];
    StudioWhereText(where);
    if (status) {
        kit_status_field(status, 0, where);
    }
}

// A press can move the caret or change the active document, so the status line's report of the
// caret is redrawn when it changes.
static Bool StudioPointed(KitObject *body, const KitEvent *e)
{
    U8 was[24];
    U8 now[24];
    StudioWhereText(was);
    Bool used = kit_event(body, e);
    StudioWhereText(now);
    if (status && strcmp(was, now)) {
        StudioWhere();
        kit_damage(status->area);
    }
    return used;
}

#include "typing.HC"

// Ctrl is forgotten when the window loses the keyboard, whose release then goes elsewhere, and
// at a press of the mouse or a menu command, which the desktop may have taken it for.
static Bool StudioEvent(KitObject *self, const KitEvent *e)
{
    class Studio *s = (class Studio *)self;

    if ((e->kind == KIT_EV_FOCUS && !e->pressed) || (e->kind == KIT_EV_BUTTON && e->pressed) ||
        e->kind == KIT_EV_MENU) {
        control_down = false;
    }

    if (e->kind == KIT_EV_MENU) {
        Command(e->code);
        return true;
    }
    if (e->kind == KIT_EV_CLOSE) {
        AskQuit(PENDING_QUIT);
        return true;
    }
    if (e->kind == KIT_EV_KEY && StudioKey(e)) {
        return true;
    }
    if (e->kind == KIT_EV_CHAR && control_down) {
        return true;
    }
    if (e->kind == KIT_EV_KEY || e->kind == KIT_EV_CHAR) {
        return Typed(s->body, e);
    }
    return StudioPointed(s->body, e);
}

static U0 StudioMeasure(KitObject *self, KitSize *wanted)
{
    kit_measure(((class Studio *)self)->body, wanted);
}

static U0 StudioPlace(KitObject *self, KitRect area)
{
    kit_place(((class Studio *)self)->body, area);
}

static U0 StudioDraw(KitObject *self, KitCanvas *canvas)
{
    StudioWhere();
    kit_draw(((class Studio *)self)->body, canvas);
}

static U0 StudioDestroy(KitObject *self)
{
    kit_destroy(((class Studio *)self)->body);
}

static const KitClassTable studio_class = {KIT_OBJECT_V1, "Studio", sizeof(class Studio), NULL,
                                           &StudioDestroy, &StudioMeasure, &StudioPlace, &StudioDraw,
                                           &StudioEvent, NULL, NULL};

// The keys go to the active pane's documents, not to the toolbar or the tree that the frame lists
// first: at launch, after each layout and after a toolbar button.
static U0 StudioFocus()
{
    KitValue v;

    v.type = KIT_VALUE_OBJECT;
    v.object = panes[active_pane];
    kit_set(frame, KIT_PROP_FOCUS, &v);
}

static U0 OnToolbar(KitObject *object, U32 what, I32 command, U0 *owner)
{
    if (what == KIT_CLICKED) {
        Command(command);
        StudioFocus();
    } else if (what == KIT_CHANGED) {
        StatusShow(command == KIT_NO_COMMAND ? notice : CommandHint(command));
        if (status) {
            kit_damage(status->area);
        }
    }
}

static U0 OnTree(KitObject *object, U32 what, I32 command, U0 *owner)
{
    if (what == KIT_ACTIVATED && command >= 0) {
        ViewOpen(command / 4, command % 4);
    } else {
        Unchanged();
    }
}

static U0 OnTabs(KitObject *object, U32 what, I32 command, U0 *owner)
{
    I32 pane = object == panes[1];
    I32 slot = ViewAt(pane, command);

    if (slot < 0) {
        return;
    }
    if (what == KIT_SELECTED) {
        ViewChosen(slot);
        Unchanged();
    } else if (what == KIT_CLOSED) {
        ViewClose(slot);
    }
}

static KitObject *ProjectTree()
{
    U8 label[] = "Sprites 0";
    KitObject *t = kit_create("Tree", &OnTree, NULL, 0);
    I32 top = kit_tree_add(t, -1, name, KIT_ICON_FOLDER, KIT_NO_COMMAND);
    I32 source = kit_tree_add(t, top, "Source", KIT_ICON_FOLDER, KIT_NO_COMMAND);
    I32 parts = kit_tree_add(t, top, "World", KIT_ICON_FOLDER, KIT_NO_COMMAND);

    kit_tree_add(t, source, code_path, KIT_ICON_FILE, ViewKey(VIEW_CODE, 0));
    kit_tree_add(t, parts, "Map", KIT_ICON_FILE, ViewKey(VIEW_MAP, 0));
    for (I32 i = 0; i < BANKS; i++) {
        label[8] = '0' + i;
        kit_tree_add(t, parts, label, KIT_ICON_FILE, ViewKey(VIEW_SPRITES, i));
    }
    kit_tree_add(t, parts, "Tiles", KIT_ICON_FILE, ViewKey(VIEW_TILES, 0));
    kit_tree_add(t, parts, "Music", KIT_ICON_FILE, ViewKey(VIEW_MUSIC, 0));
    kit_tree_expand(t, top, true);
    kit_tree_expand(t, source, true);
    kit_tree_expand(t, parts, true);
    return t;
}

#include "output.HC"

static KitObject *SplitOf(KitObject *a, KitObject *b, Bool vertical, I32 permille)
{
    KitObject *split = kit_create("Split", NULL, NULL, 0);
    kit_split_set(split, a, b, vertical, permille);
    return split;
}

// The documents over the Output pane, and the tree beside them, each only when shown.
static KitObject *StudioBody()
{
    KitObject *docs;

    docs_area = ViewPanes(&OnTabs);
    docs_split = NULL;
    log_list = NULL;
    docs = docs_area;
    if (output_on) {
        docs = docs_split = SplitOf(docs_area, OutputPane(), true, output_share);
    }
    tree = middle = NULL;
    if (!tree_on) {
        return docs;
    }
    tree = ProjectTree();
    middle = SplitOf(tree, docs, false, tree_share);
    return middle;
}

// The permille of a split that its first side holds now, after any drag of the divider.
static I32 Share(KitObject *first, KitObject *split, Bool vertical, I32 share)
{
    if (!first || !split) {
        return share;
    }
    I32 room = (vertical ? split->area.h : split->area.w) - DIVIDER;
    I32 size = vertical ? first->area.h : first->area.w;
    return room > 0 ? (size * 1000 + room - 1) / room : share;
}

static U0 StudioLayout()
{
    I32 pane = active_pane;
    KitValue column;
    KitObject *root = kit_create("Studio", NULL, NULL, 0);
    KitObject *stack = kit_create("Stack", NULL, NULL, 0);

    tree_share = Share(tree, middle, false, tree_share);
    output_share = Share(docs_area, docs_split, true, output_share);
    column.type = KIT_VALUE_INT;
    column.number = 1;
    kit_set(stack, KIT_PROP_VERTICAL, &column);
    kit_stack_add(stack, Toolbar(&OnToolbar), TOOLBAR_H);
    kit_stack_add(stack, StudioBody(), 0);
    status = kit_create("StatusLine", NULL, NULL, 0);
    kit_stack_add(stack, status, STATUS_H);
    ((class Studio *)root)->body = stack;
    kit_window_root(studio, root);
    frame = stack;
    active_pane = split_on ? pane : 0;
    StudioFocus();
    StatusShow(notice);
}

static Bool StudioOpen()
{
    studio = kit_window_open(name, STUDIO_W, STUDIO_H, STUDIO_MIN_W, STUDIO_MIN_H);
    if (!studio) {
        return false;
    }
    if (pixels_only) {
        kit_window_draw_mode(studio, KIT_DRAW_PIXELS);
    }
    tree = middle = docs_area = docs_split = NULL;
    StudioLayout();
    MenusSend(studio);
    ViewOpen(VIEW_MAP, 0);
    ViewOpen(VIEW_CODE, 0);
    return true;
}

#include "switch.HC"

// Work that must wait until no object is handling an event: a new layout, a build, which holds
// the display while the game runs, and the end of a dialog.
static U0 StudioPending()
{
    if (relayout) {
        relayout = false;
        StudioLayout();
    }
    if (run_pending) {
        Bool play = run_pending == CMD_RUN;
        run_pending = 0;
        RunBuild(play);
    }
    PromptPending();
}

I32 StudioRun()
{
    I32 result = 0;

    if (!kit_register(&studio_class) || !kit_register(&code_class) || !kit_register(&map_class) ||
        !kit_register(&art_class) || !StudioOpen()) {
        return STUDIO_NO_WINDOW;
    }
    while (!quitting) {
        result = kit_window_step(studio);
        if (result < 0) {
            break;
        }
        StudioPending();
        if (switching) {
            switching = false;
            if (!ProjectSwitch()) {
                return KERR_INVALID;
            }
        }
        TaskSleep(10);
    }
    kit_window_close(studio);
    return result;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
