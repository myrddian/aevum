/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "files.h"

/* A question over the window: lines of text, a field for a name when one is wanted, and up to three
 * buttons. It takes every event until it is answered. The answer is kept until the events are handled,
 * and ask_check then takes the question away and does it. */

#define LINES 5
#define LINE_BYTES 80
#define BUTTONS 3
#define MARGIN 16
#define TITLE_H 24
#define LINE_H 20
#define FIELD_H 20
#define BUTTON_H 24
#define BUTTON_GAP 8
#define LEAST_W 320
#define KEY_ENTER 40u
#define KEY_ESCAPE 41u
#define KEY_PAD_ENTER 88u
#define NO_ANSWER (-1)

typedef struct {
    KitObject base;
    AskKind kind;
    char title[32];
    char line[LINES][LINE_BYTES];
    int32_t lines;
    KitObject *field;
    KitObject *button[BUTTONS];
    int32_t buttons, enter;
    int32_t width[BUTTONS];
    KitRect panel;
    KitObject *grab;
    int32_t answer;
    char subject[PATH_MAX];
} Ask;

static Ask *ask;

static void ask_place(KitObject *self, KitRect a)
{
    Ask *q = (Ask *)self;
    int32_t w = LEAST_W;
    int32_t h = TITLE_H + q->lines * LINE_H + (q->field ? FIELD_H + 4 : 0) + 3 * MARGIN + BUTTON_H - 4;

    for (int32_t i = 0; i < q->lines; i++) {
        int32_t needed = (int32_t)strlen(q->line[i]) * KIT_GLYPH_W + 2 * MARGIN;
        w = needed > w ? needed : w;
    }
    w = w > a.w - 16 ? a.w - 16 : w;
    q->panel = (KitRect){(a.w - w) / 2, (a.h - h) / 2, w, h};
    if (q->field) {
        kit_place(q->field, (KitRect){q->panel.x + MARGIN, q->panel.y + TITLE_H + MARGIN + q->lines * LINE_H,
                                      w - 2 * MARGIN, FIELD_H});
    }
    int32_t x = q->panel.x + w - MARGIN;
    for (int32_t i = q->buttons - 1; i >= 0; i--) {
        x -= q->width[i];
        kit_place(q->button[i], (KitRect){x, q->panel.y + h - MARGIN - BUTTON_H + 4, q->width[i], BUTTON_H});
        x -= BUTTON_GAP;
    }
}

static void ask_draw(KitObject *self, KitCanvas *canvas)
{
    Ask *q = (Ask *)self;
    KitRect p = q->panel;

    kit_fill(canvas, p, KIT_ROLE_BAR);
    kit_shape(canvas, KIT_SHAPE_FRAME, p, KIT_ROLE_DARK);
    kit_fill(canvas, (KitRect){p.x + 1, p.y + 1, p.w - 2, TITLE_H - 1}, KIT_ROLE_SELECT);
    view_text(canvas, p.x + MARGIN, p.y + 4, q->title, sizeof(q->title), KIT_ROLE_SELECT_INK, KIT_ROLE_SELECT);
    for (int32_t i = 0; i < q->lines; i++) {
        view_text(canvas, p.x + MARGIN, p.y + TITLE_H + MARGIN - 4 + i * LINE_H, q->line[i],
                  (p.w - 2 * MARGIN) / KIT_GLYPH_W, KIT_ROLE_INK, KIT_ROLE_BAR);
    }
    kit_draw(q->field, canvas);
    for (int32_t i = 0; i < q->buttons; i++) {
        kit_draw(q->button[i], canvas);
    }
}

static void pressed(Ask *q, const KitEvent *e)
{
    if (e->pressed && e->code == 1) {
        q->grab = q->field && view_inside(q->field->area, e->x, e->y) ? q->field : 0;
        for (int32_t i = 0; i < q->buttons; i++) {
            if (view_inside(q->button[i]->area, e->x, e->y)) {
                q->grab = q->button[i];
            }
        }
    }
    if (q->grab) {
        kit_event(q->grab, e);
    }
    if (!e->pressed) {
        q->grab = 0;
    }
}

static bool ask_event(KitObject *self, const KitEvent *e)
{
    Ask *q = (Ask *)self;

    if (e->kind == KIT_EV_TIMER || e->kind == KIT_EV_THEME || e->kind == KIT_EV_FOCUS || e->kind == KIT_EV_RESIZE) {
        return false;
    }
    if (q->answer != NO_ANSWER) {
        kit_window_scoped(app.window);
        return true; /* answered: what comes after is not for this question */
    }
    if (e->kind == KIT_EV_BUTTON) {
        pressed(q, e);
    } else if (e->kind == KIT_EV_MOTION && q->grab) {
        kit_event(q->grab, e);
    } else if (e->kind == KIT_EV_KEY && e->pressed && e->code == KEY_ESCAPE) {
        q->answer = 0;
    } else if (e->kind == KIT_EV_KEY && e->pressed && (e->code == KEY_ENTER || e->code == KEY_PAD_ENTER)) {
        q->answer = q->enter;
    } else if ((e->kind == KIT_EV_KEY || e->kind == KIT_EV_CHAR) && q->field) {
        kit_event(q->field, e);
    } else {
        kit_window_scoped(app.window);
        return true;
    }
    view_mark(q->panel);
    kit_window_scoped(app.window);
    return true;
}

static void ask_destroy(KitObject *self)
{
    Ask *q = (Ask *)self;

    kit_window_modal(app.window, self, 0);
    kit_destroy(q->field);
    for (int32_t i = 0; i < q->buttons; i++) {
        kit_destroy(q->button[i]);
    }
}

static const KitClassTable ask_class = {KIT_OBJECT_V2, "FilesAsk", sizeof(Ask), 0, ask_destroy, 0,
                                        ask_place,     ask_draw,   ask_event,   0, 0,           0};

static void clicked(KitObject *button, uint32_t what, int32_t command, void *owner)
{
    (void)button;
    if (what == KIT_CLICKED) {
        ((Ask *)owner)->answer = command;
    }
}

void ask_begin(AskKind kind, const char *title)
{
    static bool registered;

    registered = registered || kit_register(&ask_class);
    kit_destroy((KitObject *)ask);
    ask = (Ask *)kit_create("FilesAsk", 0, 0, 0);
    if (ask) {
        ask->kind = kind;
        ask->answer = NO_ANSWER;
        text_add(ask->title, sizeof(ask->title), title);
    }
}

void ask_line(const char *a, const char *b, const char *c)
{
    if (ask && ask->lines < LINES) {
        char *line = ask->line[ask->lines++];
        text_add(line, LINE_BYTES, a);
        text_add(line, LINE_BYTES, b);
        text_add(line, LINE_BYTES, c);
        if (ask->base.area.w) {
            kit_place(&ask->base, ask->base.area); /* it is up already, and grows */
            view_mark(ask->base.area);
        }
    }
}

void ask_field(const char *text)
{
    KitValue smooth = {KIT_VALUE_INT, 1, 0, 0};
    KitValue v = {KIT_VALUE_TEXT, 0, text, 0};

    if (ask) {
        ask->field = kit_create("TextField", 0, 0, 0);
        kit_set(ask->field, KIT_PROP_SMOOTH, &smooth);
        kit_set(ask->field, KIT_PROP_TEXT, &v);
    }
}

void ask_button(const char *label)
{
    KitValue smooth = {KIT_VALUE_INT, 1, 0, 0};
    KitValue v = {KIT_VALUE_TEXT, 0, label, 0};

    if (ask && ask->buttons < BUTTONS) {
        KitObject *b = kit_create("Button", clicked, ask, ask->buttons);
        int32_t w = (int32_t)strlen(label) * KIT_GLYPH_W + 24;
        kit_set(b, KIT_PROP_SMOOTH, &smooth);
        kit_set(b, KIT_PROP_TEXT, &v);
        ask->width[ask->buttons] = w > 72 ? w : 72;
        ask->button[ask->buttons++] = b;
    }
}

void ask_show(const char *subject, int32_t enter)
{
    if (ask) {
        strcpy(ask->subject, subject);
        ask->enter = enter;
        kit_window_modal(app.window, &ask->base, &ask->base);
    }
}

bool ask_up(void)
{
    return ask != 0;
}

void ask_say(const char *a, const char *b, const char *c)
{
    ask_begin(ASK_SAY, "Files");
    ask_line(a, b, c);
    ask_button("OK");
    ask_show("", 0);
}

/* The end of a long path says more than its start. */
static void path_line(const char *path)
{
    const size_t room = LINE_BYTES - 13;
    size_t length = strlen(path);

    ask_line("Path    ", length > room ? "..." : "", length > room ? path + length - room + 3 : path);
}

void ask_card(const char *path)
{
    Entry e = {"", KIND_LATER, 0, -1, 0};
    KFileStat stat;
    char size[24];

    if (FileStat(path, &stat) != 0) {
        ask_say(path_name(path), " is no longer there.", "");
        return;
    }
    e.kind = stat.is_dir ? KIND_FOLDER : (uint8_t)kind_of(path, path_name(path), &e.class_index);
    e.size = (int32_t)stat.size;
    ask_begin(ASK_SAY, "Properties");
    ask_line("Name    ", *path_name(path) ? path_name(path) : "Disk", "");
    ask_line("Kind    ", kind_name(&e), "");
    if (!stat.is_dir) {
        text_size(size, sizeof(size), &e);
        ask_line("Size    ", size, " bytes");
    }
    path_line(path);
    ask_button("OK");
    ask_show(path, 0);
}

/* A name that the disk would not take is asked for again. */
static bool asked_again(AskKind kind, const char *subject, const char *name)
{
    static const char *const titles[] = {"", "", "New Folder", "Rename", "", "Put Back"};
    static const char *const does[] = {"", "", "Create", "Rename", "", "Put Back"};

    if (name_valid(name)) {
        return false;
    }
    ask_begin(kind, titles[kind]);
    ask_line("A name has 1 to 40 plain characters", "", "");
    ask_line("and no slash:", "", "");
    ask_field(name);
    ask_button("Cancel");
    ask_button(does[kind]);
    ask_show(subject, 1);
    return true;
}

void ask_check(void)
{
    static char subject[PATH_MAX];
    static char name[PATH_MAX];
    KitValue v = {KIT_VALUE_TEXT, 0, "", 0};

    if (!ask || ask->answer == NO_ANSWER) {
        return;
    }
    AskKind kind = ask->kind;
    int32_t answer = ask->answer;
    strcpy(subject, ask->subject);
    kit_get(ask->field, KIT_PROP_TEXT, &v);
    strcpy(name, v.text);
    kit_destroy(&ask->base);
    ask = 0;
    if (answer == 0 || kind == ASK_SAY) {
        return;
    }
    if (kind == ASK_NEW || kind == ASK_RENAME || kind == ASK_BACK) {
        if (asked_again(kind, subject, name)) {
            return;
        }
        if (kind == ASK_NEW) {
            edit_new_folder(name);
        } else if (kind == ASK_RENAME) {
            edit_rename(subject, name);
        } else {
            bin_back(subject, name);
        }
    } else if (kind == ASK_TAKEN) {
        edit_taken(answer);
    } else {
        bin_answer(kind, subject);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
