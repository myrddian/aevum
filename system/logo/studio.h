/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef LOGO_STUDIO_H
#define LOGO_STUDIO_H

#include "controls.h"
#include "lessons.h"
#include "logo.h"
#include <aevum.h>
#include <aevum_gui.h>

#define HISTORY 32
#define ROWS 48
#define COLUMNS 56
#define VISIBLE 16
#define PATH "/WORK/LOGO/"
#define NO_SPACE "No space to keep this."
enum { OPEN_NEW, LEAVE, CLEAR_ALL, REPLACE, LEAVE_EXAMPLE };

typedef struct {
    char code[SOURCE + 1], undo[SOURCE + 1], redo[SOURCE + 1];
    int point, anchor, top;
    bool undoable, redoable, modified;
} Editor;

typedef struct {
    World lang;
    Sheet page, previous;
    Editor editor;
    char history[HISTORY][LINE], messages[ROWS][61];
    int entries, log, scroll;
    char draft[LINE], file[41];
    int cursor, recall;
    bool undo_reset, art, unkept, kept[HISTORY];
    uint32_t stamp;
} Project;

extern Project *project;
extern int panel, mx, my, lesson, choice, focus;
extern bool standalone, session, quitting, inspect, trial, word_book;
extern int word_page;
extern char filename[41], files[10][41], notice[64];
extern int file_count, pending;
extern char listing[SOURCE + 1];

void message(const char *s);
void select_project(bool sample);
void new_project(void);
void change_panel(int next);
void undo_reset(void);
void stop_run(void);
void type_answer(int c);
int left_column(void);
int history_top(void);
void scheduled_file(void);
bool file_requested(void);
void forget_file(void); /* the run that asked for a file did not finish */
void press(int x, int y);
void input(uint32_t event);
void run(bool step);
void debug_step(void);
bool debug_key(int scan);
void debug_click(int x, int y);
void debug_draw(void);
bool watch_hidden(void);
void toggle_watch(void);
void tick(void);
void render(uint8_t *page);
void file_menu(int mode);
void choose_file(void);
void leave_picture(int action);
void ask(int action);
void answer_question(bool yes);
void save_as(void);
void recovery(void); /* save the open project, when it cannot be kept in another way */
void edit_key(int scan, bool shift, bool ctrl);
void edit_char(int c);
int line_start(int row);
int line_number(int pos);
void edit_click(int x, int y, bool extend);
void replace_text(const char *s);
bool keep(const char *s); /* false, with the message NO_SPACE, when the program is full */
void history(int move);
void keep_history(bool all);
void edit_error(int row);
void book_action(int action);
/* Practice paper. source is a page of the Book, or LESSONS plus a page of the manual. */
bool open_example(const char *code, int source); /* false when an edited example must stay */
void try_example(const char *code);              /* runs the example of the open manual page */
bool edited_example(void);                       /* it holds a change that is kept nowhere else */
void leave_example(void);                        /* without a question */
bool from_manual(void);                          /* the example on the paper is the manual's */
/* The Book's shelf and the manual. */
bool shelf_action(int action); /* false when the action belongs to another screen */
void shelf_screen(Screen *out);
void shelf_view(void);
void manual_view(void);
void manual_accept(void); /* Enter: open the chapter, try the example or turn the page */
void manual_move(int step);
void manual_click(int y);
bool manual_example(void); /* a page with an example is open */
int manual_place(void);    /* the page that is open, or was last */
void return_to_manual(int page);
void pause_sound(bool pause);
void reset_drawing(void);
void finish_run(void);
/* Navigation. focus is the ACT_ value of the outlined button, or 0. */
void focus_move(int step); /* outline the next usable button, wrapping */
void focus_clear(void);    /* back to the main area, where the screen has one */
void focus_check(void);    /* drop the outline when its button is no longer usable */
bool offered(int action);  /* the screen has a button for it */
bool focus_press(void);    /* false when nothing is outlined */
bool only_buttons(void);   /* a screen without a main area */
int control_under(int x, int y); /* index in the list, or -1 */
bool click_control(int x, int y);
void perform_action(int action); /* the one dispatcher for keys, Tab and mouse */
void set_speed(int value);
bool storage(void);
void resume_work(void);
void edited(void);
bool checkpoint(void);
void autosave(void);
int save_colour(void);
void fresh_page(void);
void copy_page(void);
void gallery(void);
void gallery_open(void);
void gallery_move(int step);
void gallery_page(int step);
void gallery_click(int x, int y);
void gallery_view(uint8_t *screen);
int picture_count(void);
extern bool learning, solved;
void learn(void);
void coach_check(void);
void coach_action(int action);
void coach_draw(void);
bool last_challenge(void);
void screen_now(Screen *out);
void draw_controls(void);
#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
