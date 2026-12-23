/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "controls.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define TOP 0
#define BOTTOM 416
/* A hint may be followed on screen by "   Enter: press   Esc: back", or stop in place of back. */
#define BUTTON_HINT 30
#define SCREEN_HINT 57

typedef struct {
    const char *name, *key;
    int x, w;
} Placed;

static bool overlaps(const Control *a, const Control *b)
{
    return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h;
}

static void plain(const char *hint, int longest)
{
    assert(*hint && (int)strlen(hint) <= longest);
    assert(!strstr(hint, "lick"));
    assert(!strstr(hint, "F9") && !strstr(hint, "F10") && !strstr(hint, "F11"));
    assert(!strstr(hint, "F12"));
}

static void sound_list(const Screen *s)
{
    Control list[MAX_CONTROLS];
    int n = list_controls(s, list);
    assert(n > 0 && n <= MAX_CONTROLS);
    if (s->panel == FILES || s->panel == CONFIRM || s->panel == SHELF) {
        assert(!*screen_hint(s)); /* one of their buttons is always outlined */
    } else {
        plain(screen_hint(s), SCREEN_HINT);
    }
    for (int i = 0; i < n; i++) {
        const Control *c = &list[i];
        assert(c->x >= 0 && c->x + c->w <= 480 && c->y >= 0 && c->y + c->h <= 448);
        assert(c->action > 0 && c->colour >= 0 && c->colour < 16);
        assert(*c->name && (int)strlen(c->name) * 8 <= c->w);
        assert((int)strlen(c->key) * 8 <= c->w);
        plain(c->hint, BUTTON_HINT);
        for (int j = 0; j < i; j++) {
            assert(!overlaps(c, &list[j]));
            assert(c->action != list[j].action);
        }
    }
}

/* Every screen Logo can reach, with every value of the details that change its buttons. */
static void every_screen(void)
{
    for (int panel = DRAW; panel <= MANUAL; panel++) {
        for (int mode = 0; mode < 3; mode++) { /* own work, book example, learn */
            bool book = panel == BOOK || panel == SHELF || panel == MANUAL;
            bool practice_panel = panel == DRAW || panel == EDIT || (mode == 1 && book);
            if (mode && !practice_panel) {
                continue;
            }
            for (int run = 0; run < (panel == DRAW ? 3 : 1); run++) { /* idle, running, paused */
                for (int bits = 0; bits < 1 << 14; bits++) {
                    Screen s = {0};
                    s.panel = panel;
                    s.trial = mode > 0;
                    s.learning = mode == 2;
                    s.running = run > 0;
                    s.paused = run == 2;
                    s.answering = run && (bits & 1);
                    s.one_key = s.answering && ((bits >> 1) & 1);
                    s.entries = bits & 1;
                    s.files = (bits >> 1) & 1;
                    s.pictures = ((bits >> 2) & 1) * 7;
                    s.solved = (bits >> 3) & 1;
                    s.session = (bits >> 4) & 1;
                    s.draft = (bits >> 5) & 1;
                    s.reference = (bits >> 6) & 1;
                    s.reading = (bits >> 7) & 1;
                    s.sample = s.reading && ((bits >> 8) & 1);
                    s.keeping = panel == CONFIRM && ((bits >> 13) & 1);
                    s.replacing = s.paper_only = (bits >> 9) & 1;
                    s.last = (bits >> 10) & 1;
                    s.first_page = (bits >> 11) & 1;
                    s.last_page = (bits >> 12) & 1;
                    s.manual = mode == 1 && ((bits >> 13) & 1);
                    sound_list(&s);
                }
            }
        }
    }
}

/* The buttons of one row, or of the screen itself when row is -1. */
static void placed(Screen s, int row, const Placed *want, int count)
{
    Control list[MAX_CONTROLS];
    int n = list_controls(&s, list), found = 0;
    for (int i = 0; i < n; i++) {
        const Control *c = &list[i];
        bool own = c->y != TOP && c->y != BOTTOM;
        if (row < 0 ? !own : c->y != row) {
            continue;
        }
        assert(found < count);
        assert(!strcmp(c->name, want[found].name) && !strcmp(c->key, want[found].key));
        assert(c->x == want[found].x && c->w == want[found].w);
        assert(c->h == (row < 0 ? 26 : 32));
        found++;
    }
    assert(found == count);
}

#define PLACED(screen, row, ...)                                                                   \
    do {                                                                                           \
        const Placed want[] = {__VA_ARGS__};                                                       \
        placed(screen, row, want, sizeof want / sizeof *want);                                     \
    } while (0)

/* The whole list, in Tab order. */
static void actions(Screen s, const int *want, int count)
{
    Control list[MAX_CONTROLS];
    assert(list_controls(&s, list) == count);
    for (int i = 0; i < count; i++) {
        assert(list[i].action == want[i]);
    }
}

#define ACTIONS(screen, ...)                                                                       \
    do {                                                                                           \
        const int want[] = {__VA_ARGS__};                                                          \
        actions(screen, want, sizeof want / sizeof *want);                                         \
    } while (0)

static void tab_order(void)
{
    Screen s = {0};
    ACTIONS(s, ACT_RUN, ACT_STEP, ACT_RESET, ACT_SPEED, ACT_FILE, ACT_BOOK, ACT_EDITOR,
            ACT_HISTORY, ACT_INSPECT, ACT_MY_WORK, ACT_LEARN);
    s.running = true;
    ACTIONS(s, ACT_RUN, ACT_STEP, ACT_STOP, ACT_RESET, ACT_SPEED);
    s.running = false;
    s.panel = GALLERY;
    s.pictures = 7;
    ACTIONS(s, ACT_PREVIOUS, ACT_NEW_PICTURE, ACT_COPY, ACT_BACK, ACT_NEXT, ACT_RUN, ACT_STEP,
            ACT_RESET, ACT_SPEED, ACT_FILE, ACT_BOOK, ACT_EDITOR, ACT_HISTORY, ACT_INSPECT,
            ACT_MY_WORK, ACT_LEARN);
    s.panel = CONFIRM;
    ACTIONS(s, ACT_CANCEL, ACT_SAVE_AS, ACT_CONFIRM);
}

static void top_bar(void)
{
    Screen s = {0};
    PLACED(s, TOP, {"File", "", 0, 52}, {"Book", "F1", 52, 52}, {"Editor", "F2", 104, 68},
           {"History", "F4", 172, 76}, {"Inspect", "F3", 248, 76}, {"My work", "Ctrl+G", 324, 92},
           {"Learn", "Ctrl+T", 416, 64});
    s.trial = true;
    PLACED(s, TOP, {"Back", "Esc", 0, 84}, {"Book", "F1", 84, 76}, {"Editor", "F2", 160, 84},
           {"Keep", "F4", 244, 124}, {"Inspect", "F3", 368, 112});
    s.draft = true; /* Esc clears the line first */
    PLACED(s, TOP, {"Back", "", 0, 84}, {"Book", "F1", 84, 76}, {"Editor", "F2", 160, 84},
           {"Keep", "F4", 244, 124}, {"Inspect", "F3", 368, 112});
    s.draft = false;
    s.panel = EDIT; /* Esc there does not leave the example */
    PLACED(s, TOP, {"Back", "", 0, 84}, {"Book", "F1", 84, 76}, {"Editor", "F2", 160, 84},
           {"Keep", "F4", 244, 124}, {"Inspect", "F3", 368, 112});
    s.panel = BOOK;
    PLACED(s, TOP, {"Back", "", 0, 84}, {"Book", "F1", 84, 76}, {"Editor", "F2", 160, 84},
           {"Keep", "F4", 244, 124}, {"Inspect", "F3", 368, 112});
}

static void learn_bar(void)
{
    Screen s = {0};
    s.trial = s.learning = true;
    PLACED(s, TOP, {"Back", "Esc", 0, 84}, {"Hint", "F1", 84, 76}, {"Retry", "Ctrl+R", 160, 84},
           {"Editor", "F2", 244, 124});
    s.draft = true; /* Esc clears the line first */
    PLACED(s, TOP, {"Back", "", 0, 84}, {"Hint", "F1", 84, 76}, {"Retry", "Ctrl+R", 160, 84},
           {"Editor", "F2", 244, 124});
    s.draft = false;
    s.solved = true;
    PLACED(s, TOP, {"Back", "Esc", 0, 84}, {"Hint", "F1", 84, 76}, {"Retry", "Ctrl+R", 160, 84},
           {"Editor", "F2", 244, 124}, {"Next", "Enter", 368, 112});
    s.draft = true; /* Enter draws the line first */
    PLACED(s, TOP, {"Back", "", 0, 84}, {"Hint", "F1", 84, 76}, {"Retry", "Ctrl+R", 160, 84},
           {"Editor", "F2", 244, 124}, {"Next", "", 368, 112});
    s.draft = false;
    s.panel = EDIT; /* Enter types a new line there, and Esc does not leave */
    PLACED(s, TOP, {"Back", "", 0, 84}, {"Hint", "F1", 84, 76}, {"Retry", "Ctrl+R", 160, 84},
           {"Paper", "F2", 244, 124}, {"Next", "", 368, 112});
    s.last = true;
    PLACED(s, TOP, {"Back", "", 0, 84}, {"Hint", "F1", 84, 76}, {"Retry", "Ctrl+R", 160, 84},
           {"Paper", "F2", 244, 124}, {"Finish", "", 368, 112});
    s.panel = DRAW;
    PLACED(s, TOP, {"Back", "Esc", 0, 84}, {"Hint", "F1", 84, 76}, {"Retry", "Ctrl+R", 160, 84},
           {"Editor", "F2", 244, 124}, {"Finish", "Enter", 368, 112});
    s.draft = true;
    PLACED(s, TOP, {"Back", "", 0, 84}, {"Hint", "F1", 84, 76}, {"Retry", "Ctrl+R", 160, 84},
           {"Editor", "F2", 244, 124}, {"Finish", "", 368, 112});
}

static void bottom_bar(void)
{
    Screen s = {0};
    PLACED(s, BOTTOM, {"Run", "F5", 8, 64}, {"Step", "F6", 84, 60}, {"Reset", "Ctrl+R", 232, 60},
           {"Speed", "F8", 300, 180});
    s.running = true;
    PLACED(s, BOTTOM, {"Pause", "F5", 8, 64}, {"Step", "F6", 84, 60}, {"Stop", "Esc", 156, 64},
           {"Reset", "Ctrl+R", 232, 60}, {"Speed", "F8", 300, 180});
    s.paused = true;
    PLACED(s, BOTTOM, {"Run", "F5", 8, 64}, {"Step", "F6", 84, 60}, {"Stop", "Esc", 156, 64},
           {"Reset", "Ctrl+R", 232, 60}, {"Speed", "F8", 300, 180});
    PLACED(s, TOP, {"Paper", "F3", 384, 96});
    s.paper_only = true;
    PLACED(s, TOP, {"Watch", "F3", 384, 96});
    s.trial = s.learning = true; /* Retry does what Reset does */
    PLACED(s, BOTTOM, {"Run", "F5", 8, 64}, {"Step", "F6", 84, 60}, {"Stop", "Esc", 156, 64},
           {"Speed", "F8", 300, 180});
    s.running = s.paused = false;
    PLACED(s, BOTTOM, {"Run", "F5", 8, 64}, {"Step", "F6", 84, 60}, {"Speed", "F8", 300, 180});
}

static void questions(void)
{
    Screen s = {0};
    s.panel = CONFIRM;
    PLACED(s, -1, {"Cancel", "Esc", 16, 128}, {"Save as", "S", 176, 128},
           {"Discard", "", 336, 128});
    s.replacing = true;
    PLACED(s, -1, {"Cancel", "Esc", 16, 128}, {"Save as", "S", 176, 128},
           {"Replace", "", 336, 128});
    s.replacing = false;
    s.keeping = s.trial = true; /* leaving an example that was changed */
    PLACED(s, -1, {"Cancel", "Esc", 16, 128}, {"Keep", "K", 176, 128}, {"Discard", "", 336, 128});
    ACTIONS(s, ACT_CANCEL, ACT_KEEP, ACT_CONFIRM);
}

static void pictures_and_history(void)
{
    Screen s = {0};
    s.panel = GALLERY;
    s.pictures = 0;
    PLACED(s, -1, {"New", "", 84, 100}, {"Back", "Esc", 304, 88});
    for (int pictures = 1; pictures <= 6; pictures += 5) {
        s.pictures = pictures;
        PLACED(s, -1, {"New", "", 84, 100}, {"Copy mine", "", 196, 96}, {"Back", "Esc", 304, 88});
    }
    s.pictures = 7;
    PLACED(s, -1, {"Prev", "", 8, 64}, {"New", "", 84, 100}, {"Copy mine", "", 196, 96},
           {"Back", "Esc", 304, 88}, {"Next", "", 404, 68});
    s.panel = HISTORY_VIEW;
    Control list[MAX_CONTROLS];
    int n = list_controls(&s, list);
    for (int i = 0; i < n; i++) {
        assert(list[i].action != ACT_KEEP_ALL);
    }
    s.entries = 1;
    PLACED(s, -1, {"Keep all", "A", 340, 128});
}

static void book_and_files(void)
{
    Screen s = {0};
    s.panel = BOOK;
    PLACED(s, -1, {"Prev", "Left", 8, 64}, {"Next", "Right", 84, 68}, {"Try it", "Enter", 164, 72},
           {"Edit", "E", 248, 68}, {"Keep", "K", 328, 68}, {"Back", "Esc", 404, 68});
    s.reference = true;
    PLACED(s, -1, {"Prev", "Left", 8, 64}, {"Next", "Right", 84, 68}, {"Back", "Esc", 404, 68});
    s.panel = FILES;
    PLACED(s, -1, {"Save program", "", 112, 256}, {"Open program", "", 112, 256},
           {"Save picture", "", 112, 256}, {"New", "", 112, 256}, {"Quit", "", 112, 256},
           {"Back", "Esc", 112, 256});
    s.session = true;
    PLACED(s, -1, {"Save program", "", 112, 256}, {"Open program", "", 112, 256},
           {"Save picture", "", 112, 256}, {"New", "", 112, 256}, {"Finish", "", 112, 256},
           {"Back", "Esc", 112, 256});
    s.panel = SAVE_AS;
    PLACED(s, -1, {"Save", "Enter", 368, 96});
    s.panel = PICTURE;
    PLACED(s, -1, {"Save", "Enter", 368, 96});
    s.panel = OPEN;
    PLACED(s, -1, {"Open", "Enter", 368, 96});
}

static void shelf_and_manual(void)
{
    Screen s = {0};
    s.panel = SHELF;
    PLACED(s, -1, {"Examples", "", 112, 256}, {"Manual", "", 112, 256},
           {"Word book", "", 112, 256}, {"Back", "Esc", 112, 256});
    s.panel = MANUAL;
    PLACED(s, -1, {"Back", "Esc", 404, 68});
    s.reading = true;
    PLACED(s, -1, {"Prev", "Left", 8, 64}, {"Next", "Right", 84, 68},
           {"Back", "Esc", 404, 68});
    s.sample = true;
    PLACED(s, -1, {"Prev", "Left", 8, 64}, {"Next", "Right", 84, 68}, {"Try it", "Enter", 164, 72},
           {"Back", "Esc", 404, 68});
    s.first_page = true; /* there is no page before it */
    PLACED(s, -1, {"Next", "Right", 84, 68}, {"Try it", "Enter", 164, 72},
           {"Back", "Esc", 404, 68});
    s.first_page = s.sample = false;
    s.last_page = true;
    PLACED(s, -1, {"Prev", "Left", 8, 64}, {"Back", "Esc", 404, 68});
}

static const char *button_hint(Screen s, int action)
{
    static Control list[MAX_CONTROLS];
    int n = list_controls(&s, list), i = 0;
    while (i < n && list[i].action != action) {
        i++;
    }
    assert(i < n);
    return list[i].hint;
}

static void hints(void)
{
    Screen s = {0};
    assert(!strcmp(screen_hint(&s), "Enter: draw it   Up: last line   Tab: buttons"));
    s.panel = BOOK;
    assert(strstr(screen_hint(&s), "Esc: back"));
    s.reference = true;
    assert(strstr(screen_hint(&s), "Esc: back"));
    s.panel = HISTORY_VIEW;
    assert(strstr(screen_hint(&s), "Esc: back"));
    s.entries = 1;
    assert(!strcmp(screen_hint(&s), "Up, Down: choose   Enter: keep   Esc: back   Tab: buttons"));
    s.panel = MANUAL;
    assert(!strcmp(screen_hint(&s), "Up, Down: choose   Enter: open   Esc: back   Tab: buttons"));
    s.reading = true;
    assert(!strcmp(screen_hint(&s), "Arrows: turn   Enter: next   Esc: back   Tab: buttons"));
    s.sample = true;
    assert(!strcmp(screen_hint(&s), "Enter: try it   Arrows: turn   Esc: back   Tab: buttons"));
    s.sample = false;
    s.last_page = true;
    assert(!strcmp(screen_hint(&s), "Left: turn back   Esc: back   Tab: buttons"));

    Screen run = {0};
    run.running = run.answering = true;
    assert(!strcmp(screen_hint(&run), "Type your answer   Enter: done   Esc: stop"));
    run.one_key = true;
    assert(!strcmp(screen_hint(&run), "Press one key   Esc: stop"));
    run.paused = true;
    assert(!strcmp(screen_hint(&run), "F6: next step   F5: keep going   Esc: stop"));

    Screen example = {0};
    example.trial = true;
    assert(!strcmp(button_hint(example, ACT_LEAVE), "Back goes to your drawing."));
    example.manual = true;
    assert(!strcmp(button_hint(example, ACT_LEAVE), "Back goes to the manual."));
}

int main(void)
{
    every_screen();
    tab_order();
    top_bar();
    learn_bar();
    bottom_bar();
    questions();
    pictures_and_history();
    book_and_files();
    shelf_and_manual();
    hints();
    puts("Logo controls passed");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
