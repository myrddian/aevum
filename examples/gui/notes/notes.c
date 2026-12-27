/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <kit.h>
#include <string.h>

/* A list of notes in a LIBKIT window, to build on the machine: cd /SRC/KIT, make, then ./NOTES on
 * the desktop. Type a note and press Enter or Add. Escape, File > Quit or the close box quits, and
 * the notes are printed on the console NOTES was started from. */
#define NOTES_MAX 16
#define NOTE_BYTES 64
#define FIELD_H 24
#define STATUS_H 20
#define ADD_W 64
#define KEY_ESCAPE 41u

enum { CMD_ADD = 1, CMD_QUIT = 2 };

static char notes[NOTES_MAX][NOTE_BYTES];
static int32_t count;
static bool quitting;
static KitObject *field, *list, *status;

/* The window's root, a class of this program's own: it holds the layout, and takes the events that
 * concern the whole window before the widgets see them. */
typedef struct {
    KitObject base;
    KitObject *layout;
} Root;

static void root_destroy(KitObject *self)
{
    kit_destroy(((Root *)self)->layout);
}

static void root_place(KitObject *self, KitRect area)
{
    kit_place(((Root *)self)->layout, area);
}

static void root_draw(KitObject *self, KitCanvas *canvas)
{
    kit_draw(((Root *)self)->layout, canvas);
}

static bool root_event(KitObject *self, const KitEvent *e)
{
    bool escape = e->kind == KIT_EV_KEY && e->pressed && e->code == KEY_ESCAPE;
    bool quit = e->kind == KIT_EV_MENU && e->code == CMD_QUIT;

    if (escape || quit) {
        quitting = true;
        return true;
    }
    return kit_event(((Root *)self)->layout, e);
}

static const KitClassTable root_class = {
    KIT_OBJECT_V2, "NotesRoot", sizeof(Root), 0, root_destroy, 0, root_place, root_draw, root_event, 0, 0, 0,
};

static void set_text(KitObject *object, const char *text)
{
    KitValue value = {KIT_VALUE_TEXT, 0, text, 0};

    kit_set(object, KIT_PROP_TEXT, &value);
}

/* Takes the field's text as a new note: the Add button's click and the field's Enter. */
static void add_note(void)
{
    KitValue value;

    if (kit_get(field, KIT_PROP_TEXT, &value) != 0 || !value.text[0]) {
        return;
    }
    if (count == NOTES_MAX) {
        kit_status_text(status, "The list is full");
        return;
    }
    strncpy(notes[count], value.text, NOTE_BYTES - 1);
    kit_list_add(list, notes[count], KIT_ICON_FILE);
    count++;
    set_text(field, "");
    kit_status_text(status, "Added");
}

/* The pressed Add button took the keys with it, so they go back to the field for the next note. */
static void notified(KitObject *object, uint32_t what, int32_t command, void *owner)
{
    KitValue keys = {KIT_VALUE_OBJECT, 0, 0, field};

    (void)object;
    if (command == CMD_ADD && (what == KIT_CLICKED || what == KIT_ACTIVATED)) {
        add_note();
        kit_set(owner, KIT_PROP_FOCUS, &keys);
    }
}

/* A row of the field and the button over the list, with the status line below. */
static KitObject *make_layout(void)
{
    KitObject *column = kit_create("Stack", 0, 0, 0);
    KitObject *row = kit_create("Stack", 0, 0, 0);
    KitObject *add = kit_create("Button", notified, column, CMD_ADD);
    KitValue vertical = {KIT_VALUE_INT, 1, 0, 0};

    field = kit_create("TextField", notified, column, CMD_ADD);
    list = kit_create("List", 0, 0, 0);
    status = kit_create("StatusLine", 0, 0, 0);
    set_text(add, "Add");
    kit_status_text(status, "Type a note and press Enter");
    kit_stack_add(row, field, 0);
    kit_stack_add(row, add, ADD_W);
    kit_set(column, KIT_PROP_VERTICAL, &vertical);
    kit_stack_add(column, row, FIELD_H);
    kit_stack_add(column, list, 0);
    kit_stack_add(column, status, STATUS_H);
    return column;
}

static void send_menu(KitWindow *window)
{
    KitMenu *menu = kit_menu_begin("Notes");

    kit_menu_title(menu, "&File");
    kit_menu_item(menu, "Quit", "Esc", CMD_QUIT, 0);
    kit_menu_send(window, menu);
}

int main(void)
{
    KitWindow *window = kit_window_open("Notes", 320, 240, 160, 128);
    KitObject *root;

    if (!window) {
        Print("NOTES needs the desktop and a free window.\n");
        return 1;
    }
    kit_register(&root_class);
    root = kit_create("NotesRoot", 0, 0, 0);
    if (!root) {
        kit_window_close(window);
        return 1;
    }
    ((Root *)root)->layout = make_layout();
    kit_window_root(window, root);
    send_menu(window);
    while (!quitting && kit_window_step(window) == 0) {
        TaskSleep(10);
    }
    kit_window_close(window);
    for (int32_t i = 0; i < count; i++) {
        Print("%s\n", notes[i]);
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
