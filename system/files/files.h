/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_FILES_H
#define AEVUM_FILES_H

#include "../gui/desktop_protocol.h"
#include "../libkit/kit.h"
#include "model.h"

/* FILES, the file explorer (/BIN/FILES). model.h is what it knows of the disk. The rest of the program
 * is here: files.c the loop, view.c the window, rows.c the tree's and the list's rows, browse.c where it
 * is, menus.c the menus and what is on in them, command.c what each command does, edit.c changes,
 * bin.c the Trash's commands, drag.c dragging, ask.c the questions and desk.c requests to the desktop. */

#define FILES_W 800
#define FILES_H 512
#define FILES_MIN_W 480
#define FILES_MIN_H 256

/* What the user can ask for, by menu, key, button or pointer. The first ones are in menus. */
typedef enum {
    CMD_NONE,
    CMD_OPEN,
    CMD_OPEN_TEXT,
    CMD_NEW_FOLDER,
    CMD_RENAME,
    CMD_PROPERTIES,
    CMD_TRASH,
    CMD_PUT_BACK,
    CMD_DELETE,
    CMD_EMPTY,
    CMD_CLOSE,
    CMD_CUT,
    CMD_COPY,
    CMD_PASTE,
    CMD_BACK,
    CMD_FORWARD,
    CMD_UP,
    CMD_BY_NAME,
    CMD_BY_KIND,
    CMD_BY_SIZE,
    CMD_STOP, /* the work under way */
    CMD_MENU_END,
    CMD_TYPED,  /* the path field's text */
    CMD_WALK,   /* to the tree's folder value */
    CMD_TOGGLE, /* the tree's folder value, open or shut */
    CMD_CONTEXT,
    CMD_DROP,
    CMD_WHERE /* the desktop asks for a folder */
} Command;

/* A command waits until the events of a turn are handled, with what was chosen when it was given: a key
 * pressed after it must not change what it does. */
typedef struct {
    Command command;
    int32_t value;
    int32_t x, y;
    char path[PATH_MAX]; /* what was chosen, or empty */
} Act;

#define ACTS_MAX 16
#define HISTORY_MAX 16

typedef enum { ASK_NONE, ASK_SAY, ASK_NEW, ASK_RENAME, ASK_TAKEN, ASK_BACK, ASK_DELETE, ASK_EMPTY } AskKind;

/* The one window's state. */
typedef struct {
    KitWindow *window;
    KitObject *view;
    KitObject *bar, *where, *panes, *tree, *list, *stop;
    KitObject *focus; /* where, tree or list, which has the keys */
    KitObject *popup;
    bool popup_done; /* it closed itself, and is to be destroyed */
    bool closing;
    Act acts[ACTS_MAX];
    int32_t act_count;
    char history[HISTORY_MAX][PATH_MAX];
    int32_t history_count, history_at;
    char clip[PATH_MAX]; /* what was cut or copied, or empty */
    bool clip_cut;
    uint32_t enabled; /* a bit for each command that is on */
    uint32_t free;    /* the clusters free on the disk shown, once a second */
    uint32_t request; /* the number of the desktop's last request for a folder */
    bool dragging;
    char drag[PATH_MAX]; /* what is dragged */
    char drop[PATH_MAX]; /* and the folder it is over, or empty */
} App;

extern App app;
extern Folder folder;
extern Tree tree;

/* text.c: strings for people. Each keeps to max bytes with the NUL. */
void text_add(char *out, size_t max, const char *text);
void text_number(char *out, size_t max, uint32_t number); /* with commas */
void text_size(char *out, size_t max, const Entry *e);    /* "4 items" or "1,204" */
void text_free(char *out, size_t max, uint32_t clusters);
const char *text_error(int32_t status);

/* view.c */
KitObject *view_create(void);
void view_focus(KitObject *control);
void view_status(void); /* works out the status line, and draws it when it changed */
void view_mark(KitRect r);
bool view_inside(KitRect a, int32_t x, int32_t y);
void view_text(KitCanvas *canvas, int32_t x, int32_t y, const char *s, int32_t room, uint8_t ink, uint8_t paper);

/* rows.c */
void rows_start(void);
void rows_list(void); /* the folder shown changed */
void rows_tree(void);
void rows_choose(KitObject *table, int32_t row);
int32_t rows_chosen(KitObject *table);

/* browse.c */
bool browse_go(const char *path); /* false after a message when it cannot be shown */
void browse_to(const char *path); /* the folder that holds path, with path chosen */
void browse_step(int32_t by);     /* back or forward */
void browse_up(void);
void browse_typed(void);
void browse_walk(int32_t node);
void browse_toggle(int32_t node);
void browse_where(void);
void browse_sort(Sort sort);
void browse_reload(const char *choose); /* reads the folder again, with that name chosen, or the same one */
void browse_check(void);                /* once a second */
bool browse_look(void);                 /* finds out more of the entries. Whether there is more to do */
void browse_open(const char *path);

/* menus.c */
void menus_send(void);   /* gives the desktop menus that changed, a turn after the last change */
void menus_settle(void); /* brings the menus and the toolbar in line with what can be done */
bool menus_on(Command command);
void menus_popup(const Act *act);

/* command.c */
void command_add(Command command, int32_t value, int32_t x, int32_t y);
void command_chosen(char *out); /* the path of what is chosen, or empty */
void command_run(void);         /* those that wait */

/* edit.c */
void edit_new_folder(const char *name);
void edit_rename(const char *path, const char *name);
void edit_transfer(WorkOp op, const char *from, const char *dir, bool cut);
void edit_start(void);
void edit_taken(int32_t answer);
void edit_check(void); /* follows the work under way */
void edit_status(char *out, size_t max);
bool edit_busy(void);

/* bin.c */
void bin_put(const char *path);
void bin_back(const char *path, const char *name);
void bin_delete(const char *path);
void bin_empty(void);
void bin_answer(AskKind kind, const char *path); /* yes, to deleting it */
bool bin_holds(const char *path); /* whether path is an item in the Trash, not the Trash itself */

/* drag.c */
void drag_start(void);
bool drag_event(const KitEvent *e);
void drag_drop(const char *from);

/* ask.c: a question over the window. Its first button is what Escape gives, answer 0. */
void ask_begin(AskKind kind, const char *title);
void ask_line(const char *a, const char *b, const char *c);
void ask_field(const char *text);
void ask_button(const char *label);
void ask_show(const char *subject, int32_t enter); /* enter is the button that Return presses */
bool ask_up(void);
void ask_check(void); /* does what was answered */
void ask_say(const char *a, const char *b, const char *c); /* a message with an OK button */
void ask_card(const char *path);

/* desk.c */
int32_t desk_launch(const char *path, uint32_t how);
int32_t desk_where(DesktopFile *out);

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
