/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <kernel.h>
#include <string.h>

#include "../libgui/protocol.h"
#include "about.h"

/* ABOUT: a small window naming the system, with its kernel, display, memory, disk, frame rate and
 * uptime. The desktop starts it from the System corner and keeps one open (system/gui/single_window.HC).
 * OK, Return, Escape and the close box close it. A figure whose source does not answer when the window
 * opens has no row. Once a second the figures are read again and only the values that changed are
 * drawn, as one step. */

#define TITLE "About AEVUM"
#define TURN_MS 50 /* the sleep between turns: soon enough for a key, and little work while idle */
#define WIDTH 360
#define MARGIN_X 24
#define MARGIN_Y 16
#define NAME_W 96
#define ROW_H 20
#define RULE_H 20
#define BUTTON_W 72
#define BUTTON_H 24
#define KEY_RETURN 40u
#define KEY_ESCAPE 41u
#define KEY_ENTER 88u /* the keypad's */

typedef struct {
    KitObject base;
    KitObject *column;
    KitObject *value[ABOUT_FIGURES]; /* the label of each figure shown, or null */
    bool incomplete; /* memory ran out while it was built */
    bool closing;
} AboutView;

static void view_destroy(KitObject *self)
{
    kit_destroy(((AboutView *)self)->column);
}

static void view_place(KitObject *self, KitRect a)
{
    kit_place(((AboutView *)self)->column,
              (KitRect){a.x + MARGIN_X, a.y + MARGIN_Y, a.w - 2 * MARGIN_X, a.h - 2 * MARGIN_Y});
}

static void view_draw(KitObject *self, KitCanvas *canvas)
{
    kit_draw(((AboutView *)self)->column, canvas);
}

/* The close box's request is left to the window host, which closes a window whose root does not
 * take it. */
static bool view_event(KitObject *self, const KitEvent *e)
{
    AboutView *v = (AboutView *)self;

    if (e->kind == KIT_EV_KEY && e->pressed &&
        (e->code == KEY_RETURN || e->code == KEY_ESCAPE || e->code == KEY_ENTER)) {
        v->closing = true;
        return true;
    }
    return kit_event(v->column, e);
}

static const KitClassTable view_class = {KIT_OBJECT_V2, "AboutView", sizeof(AboutView), 0, view_destroy, 0,
                                         view_place,    view_draw,   view_event,        0, 0,            0};

static void ok_clicked(KitObject *button, uint32_t what, int32_t command, void *owner)
{
    (void)button;
    (void)command;
    if (what == KIT_CLICKED) {
        ((AboutView *)owner)->closing = true;
    }
}

static void set_text(KitObject *object, const char *text)
{
    KitValue value = {KIT_VALUE_TEXT, 0, text, 0};

    kit_set(object, KIT_PROP_TEXT, &value);
}

/* An object showing text, if any. When memory runs out it is null, which every kit call ignores, and
 * v->incomplete says so. */
static KitObject *make(AboutView *v, const char *class_name, const char *text)
{
    KitObject *object = kit_create(class_name, ok_clicked, v, 0);

    v->incomplete = v->incomplete || !object;
    if (text) {
        set_text(object, text);
    }
    return object;
}

static void add_figures(AboutView *v, const AboutFigures *figures)
{
    for (int32_t i = 0; i < ABOUT_FIGURES; i++) {
        if (figures->text[i][0]) {
            KitObject *row = make(v, "Stack", 0);
            v->value[i] = make(v, "Label", figures->text[i]);
            kit_stack_add(row, make(v, "Label", about_figure_name(i)), NAME_W);
            kit_stack_add(row, v->value[i], 0);
            kit_stack_add(v->column, row, ROW_H);
        }
    }
}

/* The window's contents, top to bottom, or null when memory runs out: the program then ends, and its
 * memory with it. The empty label above the button takes the height that is left, so the button stays
 * at the foot when the window grows. */
static AboutView *build(const AboutFigures *figures)
{
    AboutView *v = (AboutView *)kit_create("AboutView", 0, 0, 0);
    KitValue down = {KIT_VALUE_INT, 1, 0, 0};

    if (!v) {
        return 0;
    }
    KitObject *foot = make(v, "Stack", 0);
    v->column = make(v, "Stack", 0);
    kit_set(v->column, KIT_PROP_VERTICAL, &down);
    kit_stack_add(v->column, make(v, "AboutHeading", "AEVUM"), KIT_GLYPH_H * ABOUT_SCALE);
    kit_stack_add(v->column, make(v, "Label", "A 32-bit workstation that never existed"), KIT_GLYPH_H);
    kit_stack_add(v->column, make(v, "AboutRule", 0), RULE_H);
    add_figures(v, figures);
    kit_stack_add(v->column, make(v, "AboutRule", 0), RULE_H);
    kit_stack_add(v->column, make(v, "Label", "Copyright (c) 2026 Enzo Reyes"), KIT_GLYPH_H);
    kit_stack_add(v->column, make(v, "Label", "Licensed under GPL-3.0-or-later"), KIT_GLYPH_H);
    kit_stack_add(v->column, make(v, "Label", ""), 0);
    kit_stack_add(foot, make(v, "Label", ""), 0);
    kit_stack_add(foot, make(v, "Button", "OK"), BUTTON_W);
    kit_stack_add(v->column, foot, BUTTON_H);
    return v->incomplete ? 0 : v;
}

static int32_t height(const AboutFigures *figures)
{
    int32_t h = 2 * MARGIN_Y + (ABOUT_SCALE + 3) * KIT_GLYPH_H + 2 * RULE_H + MARGIN_Y + BUTTON_H;

    for (int32_t i = 0; i < ABOUT_FIGURES; i++) {
        h += figures->text[i][0] ? ROW_H : 0;
    }
    return (h + KIT_GLYPH_H - 1) / KIT_GLYPH_H * KIT_GLYPH_H;
}

/* Draws the values that changed. One whose source stopped answering keeps its last text. */
static void refresh(KitWindow *kw, AboutView *v, AboutFigures *shown)
{
    AboutFigures now;

    about_figures_read(&now, false);
    for (int32_t i = 0; i < ABOUT_FIGURES; i++) {
        if (v->value[i] && now.text[i][0] && strcmp(now.text[i], shown->text[i]) != 0) {
            strcpy(shown->text[i], now.text[i]);
            set_text(v->value[i], now.text[i]);
            kit_window_damage(kw, v->value[i]->area);
        }
    }
}

/* Says why the window did not open. */
static void explain(int32_t status)
{
    if (PortFind(GUI_SERVICE) < 0) {
        Print("ABOUT needs the desktop.\n");
    } else if (status == KERR_NO_SPACE) {
        Print("ABOUT: no room for another window. Close one first.\n");
    } else {
        Print("ABOUT: cannot open its window, error %d.\n", status);
    }
}

int main(void)
{
    AboutFigures shown;
    AboutView *v;
    KitWindow *kw;
    uint32_t second = TimeMs() / 1000u;

    kit_register(&view_class);
    kit_register(&about_heading_class);
    kit_register(&about_rule_class);
    about_figures_read(&shown, true);
    v = build(&shown);
    if (!v) {
        Print("ABOUT: out of memory.\n");
        return 1;
    }
    kw = kit_window_open(TITLE, WIDTH, height(&shown), WIDTH, height(&shown));
    if (!kw) {
        explain(kit_window_open_status());
        return 1;
    }
    kit_window_root(kw, (KitObject *)v);
    while (kit_window_step(kw) == 0 && !v->closing) {
        TaskSleep(TURN_MS);
        if (TimeMs() / 1000u != second) {
            second = TimeMs() / 1000u;
            refresh(kw, v, &shown);
        }
    }
    kit_window_close(kw);
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
