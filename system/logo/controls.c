/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "controls.h"

#define COUNT(table) ((int)(sizeof(table) / sizeof *(table)))

/* Each table entry is x, y, w, h, action, colour, name, key, hint. A screen's own buttons are
 * where they are drawn. The top bar entries cover their whole click area. A hint is short enough
 * to leave room for the keys that press the button. */

static const Control run_button = {8, 416, 64, 32, ACT_RUN, 11, "Run", "F5",
                                   "Run draws your program."};
static const Control pause_button = {8, 416, 64, 32, ACT_RUN, 11, "Pause", "F5",
                                     "Pause waits. F5 goes on."};
static const Control step_button = {84, 416, 60, 32, ACT_STEP, 12, "Step", "F6",
                                    "Step does one thing at a time."};
static const Control stop_button = {156, 416, 64, 32, ACT_STOP, 14, "Stop", "Esc",
                                    "Stop ends your program."};
static const Control reset_button = {232, 416, 60, 32, ACT_RESET, 7, "Reset", "Ctrl+R",
                                     "Reset gives you clean paper."};
static const Control speed_button = {300, 416, 180, 32, ACT_SPEED, 10, "Speed", "F8",
                                     "Speed: slow or fast turtle."};

static const Control own_bar[] = {
    {0, 0, 52, 32, ACT_FILE, 11, "File", "", "File saves and opens work."},
    {52, 0, 52, 32, ACT_BOOK, 7, "Book", "F1", "Book shows you what to try."},
    {104, 0, 68, 32, ACT_EDITOR, 7, "Editor", "F2", "Editor is for long programs."},
    {172, 0, 76, 32, ACT_HISTORY, 7, "History", "F4", "History shows what you typed."},
    {248, 0, 76, 32, ACT_INSPECT, 7, "Inspect", "F3", "Inspect shows the turtle."},
    {324, 0, 92, 32, ACT_MY_WORK, 7, "My work", "Ctrl+G", "My work has your pictures."},
    {416, 0, 64, 32, ACT_LEARN, 10, "Learn", "Ctrl+T", "Learn gives you a challenge."},
};

static const Control example_bar[] = {
    {0, 0, 84, 32, ACT_LEAVE, 11, "Back", "Esc", "Back goes to your drawing."},
    {84, 0, 76, 32, ACT_BOOK, 7, "Book", "F1", "Book shows you what to try."},
    {160, 0, 84, 32, ACT_EDITOR, 7, "Editor", "F2", "Editor shows the program."},
    {244, 0, 124, 32, ACT_KEEP, 7, "Keep", "", "Keep saves it in your program."},
    {368, 0, 112, 32, ACT_INSPECT, 7, "Inspect", "F3", "Inspect shows the turtle."},
};

static const Control learn_back = {0, 0, 84, 32, ACT_LEAVE, 7, "Back", "Esc",
                                   "Back goes to your drawing."};
static const Control learn_hint = {84, 0, 76, 32, ACT_HINT, 10, "Hint", "F1",
                                   "Hint helps you solve it."};
static const Control learn_retry = {160, 0, 84, 32, ACT_RETRY, 7, "Retry", "Ctrl+R",
                                    "Retry gives you clean paper."};
static const Control learn_editor = {244, 0, 124, 32, ACT_EDITOR, 7, "Editor", "F2",
                                     "Editor is for long programs."};
static const Control learn_paper = {244, 0, 124, 32, ACT_EDITOR, 7, "Paper", "F2",
                                    "Paper shows your drawing."};
static const Control learn_next = {368, 0, 112, 32, ACT_CHALLENGE, 11, "Next", "Enter",
                                   "Next goes to a new challenge."};
static const Control learn_finish = {368, 0, 112, 32, ACT_CHALLENGE, 11, "Finish", "Enter",
                                     "Finish ends the challenges."};

static const Control paper_button = {384, 0, 96, 32, ACT_WATCH, 12, "Paper", "F3",
                                     "Paper hides the watch panel."};
static const Control watch_button = {384, 0, 96, 32, ACT_WATCH, 12, "Watch", "F3",
                                     "Watch shows names and values."};

static const Control book_prev = {8, 316, 64, 26, ACT_PREVIOUS, 7, "Prev", "Left",
                                  "Prev goes back a page."};
static const Control book_next = {84, 316, 68, 26, ACT_NEXT, 7, "Next", "Right",
                                  "Next turns the page."};
static const Control try_button = {164, 316, 72, 26, ACT_TRY, 11, "Try it", "Enter",
                                   "Try it runs this example."};
static const Control edit_button = {248, 316, 68, 26, ACT_EDIT_EXAMPLE, 12, "Edit", "E",
                                    "Edit lets you change it."};
static const Control keep_button = {328, 316, 68, 26, ACT_KEEP_EXAMPLE, 10, "Keep", "K",
                                    "Keep saves it in your program."};
static const Control chapters_button = {248, 316, 84, 26, ACT_CHAPTERS, 12, "Chapters", "",
                                        "Chapters lists every topic."};
static const Control page_back = {404, 316, 68, 26, ACT_BACK, 7, "Back", "Esc",
                                  "Back closes this page."};

static const Control file_items[] = {
    {112, 94, 256, 26, ACT_SAVE_PROGRAM, 7, "Save program", "", "Save your program to the disk."},
    {112, 134, 256, 26, ACT_OPEN_PROGRAM, 7, "Open program", "", "Open a program you saved."},
    {112, 174, 256, 26, ACT_SAVE_PICTURE, 7, "Save picture", "", "Save your drawing to the disk."},
    {112, 214, 256, 26, ACT_NEW, 7, "New", "", "Start again with clean paper."},
    {112, 254, 256, 26, ACT_QUIT, 7, "Quit", "", "Quit closes Logo."},
    {112, 294, 256, 26, ACT_BACK, 7, "Back", "Esc", "Back goes to your drawing."},
};
static const Control finish_item = {112, 254, 256, 26, ACT_QUIT, 7, "Finish", "",
                                    "Finish closes this picture."};

static const Control cancel_button = {16, 208, 128, 26, ACT_CANCEL, 7, "Cancel", "Esc",
                                      "Cancel changes nothing."};
static const Control save_as_button = {176, 208, 128, 26, ACT_SAVE_AS, 11, "Save as", "S",
                                       "Save it under a new name."};
static const Control replace_button = {336, 208, 128, 26, ACT_CONFIRM, 14, "Replace", "",
                                       "Replace writes over the file."};
static const Control discard_button = {336, 208, 128, 26, ACT_CONFIRM, 14, "Discard", "",
                                       "Discard throws your work away."};

static const Control keep_answer = {176, 208, 128, 26, ACT_KEEP, 11, "Keep", "K",
                                    "Keep saves it in your program."};
static const Control discard_change = {336, 208, 128, 26, ACT_CONFIRM, 14, "Discard", "",
                                       "Discard drops your changes."};

static const Control save_button = {368, 80, 96, 26, ACT_NAMED, 10, "Save", "Enter",
                                    "Save with this name."};
static const Control open_button = {368, 80, 96, 26, ACT_NAMED, 10, "Open", "Enter",
                                    "Open the program you named."};

static const Control keep_all_button = {340, 317, 128, 26, ACT_KEEP_ALL, 11, "Keep all", "A",
                                        "Keep every line you typed."};

static const Control gallery_prev = {8, 316, 64, 26, ACT_PREVIOUS, 7, "Prev", "",
                                     "Prev shows older pictures."};
static const Control gallery_new = {84, 316, 100, 26, ACT_NEW_PICTURE, 11, "New", "",
                                    "New gives you a blank picture."};
static const Control gallery_copy = {196, 316, 96, 26, ACT_COPY, 12, "Copy mine", "",
                                     "Copy the one you are drawing."};
static const Control gallery_back = {304, 316, 88, 26, ACT_BACK, 7, "Back", "Esc",
                                     "Back goes to your drawing."};
static const Control gallery_next = {404, 316, 68, 26, ACT_NEXT, 7, "Next", "",
                                     "Next shows more pictures."};

static const Control shelf_items[] = {
    {112, 134, 256, 26, ACT_EXAMPLES, 7, "Examples", "", "Examples are programs to try."},
    {112, 174, 256, 26, ACT_MANUAL, 7, "Manual", "", "Manual tells what Logo does."},
    {112, 214, 256, 26, ACT_WORDS, 7, "Word book", "", "Word book lists every word."},
    {112, 254, 256, 26, ACT_BACK, 7, "Back", "Esc", "Back closes the Book."},
};

static int add(Control *out, int n, const Control *control)
{
    out[n] = *control;
    return n + 1;
}

static int add_all(Control *out, int n, const Control *table, int count)
{
    for (int i = 0; i < count; i++) {
        n = add(out, n, &table[i]);
    }
    return n;
}

/* The listed button with this action. The caller must have added it. */
static Control *listed(Control *out, int action)
{
    while (out->action != action) {
        out++;
    }
    return out;
}

static int book_buttons(const Screen *s, Control *out)
{
    int n = add(out, 0, &book_prev);
    n = add(out, n, &book_next);
    if (!s->reference) {
        n = add(out, n, &try_button);
        n = add(out, n, &edit_button);
        n = add(out, n, &keep_button);
    }
    return add(out, n, &page_back);
}

static int manual_buttons(const Screen *s, Control *out)
{
    int n = 0;
    if (s->reading && !s->first_page) {
        n = add(out, n, &book_prev);
    }
    if (s->reading && !s->last_page) {
        n = add(out, n, &book_next);
    }
    if (s->sample) {
        n = add(out, n, &try_button);
    }
    if (s->reading) {
        n = add(out, n, &chapters_button);
    }
    return add(out, n, &page_back);
}

static int gallery_buttons(const Screen *s, Control *out)
{
    bool pages = s->pictures > PICTURES_PER_PAGE;
    int n = 0;
    if (pages) {
        n = add(out, n, &gallery_prev);
    }
    n = add(out, n, &gallery_new);
    if (s->pictures) {
        n = add(out, n, &gallery_copy);
    }
    n = add(out, n, &gallery_back);
    if (pages) {
        n = add(out, n, &gallery_next);
    }
    return n;
}

static int question_buttons(const Screen *s, Control *out)
{
    int n = add(out, 0, &cancel_button);
    if (s->keeping) {
        n = add(out, n, &keep_answer);
        return add(out, n, &discard_change);
    }
    n = add(out, n, &save_as_button);
    return add(out, n, s->replacing ? &replace_button : &discard_button);
}

/* The buttons inside the screen, between the two bars. */
static int screen_buttons(const Screen *s, Control *out)
{
    int n;
    switch (s->panel) {
    case BOOK:
        return book_buttons(s, out);
    case MANUAL:
        return manual_buttons(s, out);
    case GALLERY:
        return gallery_buttons(s, out);
    case CONFIRM:
        return question_buttons(s, out);
    case FILES:
        n = add_all(out, 0, file_items, COUNT(file_items));
        if (s->session) {
            *listed(out, ACT_QUIT) = finish_item;
        }
        return n;
    case SHELF:
        return add_all(out, 0, shelf_items, COUNT(shelf_items));
    case SAVE_AS:
    case PICTURE:
        return add(out, 0, &save_button);
    case OPEN:
        return add(out, 0, &open_button);
    case HISTORY_VIEW:
        return s->entries ? add(out, 0, &keep_all_button) : 0;
    default:
        return 0;
    }
}

static int bottom_bar(const Screen *s, Control *out, int n)
{
    n = add(out, n, s->running && !s->paused ? &pause_button : &run_button);
    n = add(out, n, &step_button);
    if (s->running || s->paused) {
        n = add(out, n, &stop_button);
    }
    if (!s->learning) { /* Retry in the top bar does all of this and more */
        n = add(out, n, &reset_button);
    }
    return add(out, n, &speed_button);
}

static int learn_bar(const Screen *s, Control *out, int n)
{
    n = add(out, n, &learn_back);
    n = add(out, n, &learn_hint);
    n = add(out, n, &learn_retry);
    n = add(out, n, s->panel == EDIT ? &learn_paper : &learn_editor);
    if (s->solved) {
        n = add(out, n, s->last ? &learn_finish : &learn_next);
        if (s->panel == EDIT || s->draft) {
            listed(out, ACT_CHALLENGE)->key = ""; /* Enter is for the program or the line */
        }
    }
    return n;
}

static int top_bar(const Screen *s, Control *out, int n)
{
    if (s->paused) {
        return add(out, n, s->paper_only ? &watch_button : &paper_button);
    }
    if (s->running) {
        return n;
    }
    if (!s->learning && !s->trial) {
        return add_all(out, n, own_bar, COUNT(own_bar));
    }
    n = s->learning ? learn_bar(s, out, n) : add_all(out, n, example_bar, COUNT(example_bar));
    if (s->manual) {
        listed(out, ACT_LEAVE)->hint = "Back goes to the manual.";
    }
    if (s->panel != DRAW || s->draft) {
        listed(out, ACT_LEAVE)->key = ""; /* Esc does something else first */
    }
    return n;
}

int list_controls(const Screen *screen, Control *out)
{
    int n = screen_buttons(screen, out);
    if (screen->panel == CONFIRM) {
        return n;
    }
    n = bottom_bar(screen, out, n);
    return top_bar(screen, out, n);
}

static const char *paper_hint(const Screen *s)
{
    if (s->paused) {
        return "F6: next step   F5: keep going   Esc: stop";
    }
    if (s->running) {
        return "F5: pause   F6: one step   Esc: stop";
    }
    if (s->draft) {
        return "Enter: draw it   Esc: clear line   Tab: buttons";
    }
    if (s->learning && s->solved) {
        return "You did it!   Enter: go on   Tab: buttons";
    }
    return "Enter: draw it   Up: last line   Tab: buttons";
}

static const char *manual_hint(const Screen *s)
{
    if (!s->reading) {
        return "Up, Down: choose   Enter: open   Esc: back   Tab: buttons";
    }
    if (s->sample) {
        return "Enter: try it   Arrows: turn   Esc: back   Tab: buttons";
    }
    return s->last_page ? "Left: turn back   Esc: back   Tab: buttons"
                        : "Arrows: turn   Enter: next   Esc: back   Tab: buttons";
}

const char *screen_hint(const Screen *screen)
{
    switch (screen->panel) {
    case EDIT:
        return "Type your program   F5: run   Esc: buttons";
    case BOOK:
        return screen->reference ? "Left, Right: turn page   Esc: back   Tab: buttons"
                                 : "Enter: try it   Arrows: turn   Esc: back   Tab: buttons";
    case FILES:
        return "Up, Down: choose   Enter: pick   Tab: buttons";
    case OPEN:
        return screen->files ? "Up, Down: choose   Enter: open   Esc: cancel"
                             : "Type a name   Enter: open   Esc: cancel";
    case SAVE_AS:
    case PICTURE:
        return "Type a name   Enter: save   Esc: cancel";
    case CONFIRM:
        return "Tab: choose   Enter: press   Esc: cancel";
    case HISTORY_VIEW:
        return screen->entries ? "Up, Down: choose   Enter: keep it   Tab: buttons"
                               : "Nothing typed yet.   Esc: back   Tab: buttons";
    case GALLERY:
        return screen->pictures ? "Arrows: choose   Enter: open   Tab: buttons"
                                : "Enter: new picture   Esc: back   Tab: buttons";
    case SHELF:
        return "Tab: choose   Enter: open   Esc: back";
    case MANUAL:
        return manual_hint(screen);
    default:
        return paper_hint(screen);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
