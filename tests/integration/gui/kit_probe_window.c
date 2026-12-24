/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <aevum.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* The window host on the V2 desktop. Each check opens a 400 x 300 window, feeds it event words
 * through kit_window_input, steps it and reads back the image it drew. */

#define W 400
#define H 304 /* 300 rounded up to whole 16 pixel cells, as kit_window_open does */
#define MIN_W 320
#define MIN_H 200

/* Fills its area with the role in its flags and counts the timer and wheel events it gets. */
typedef struct {
    KitObject base;
    int32_t timers;
    int32_t wheels;
    uint32_t wheel_code;
    int32_t wheel_x;
} Counter;

static void counter_draw(KitObject *self, KitCanvas *canvas)
{
    kit_fill(canvas, self->area, (uint8_t)self->flags);
}

static bool counter_event(KitObject *self, const KitEvent *e)
{
    Counter *c = (Counter *)self;
    if (e->kind == KIT_EV_TIMER) {
        c->timers++;
    } else if (e->kind == KIT_EV_WHEEL) {
        c->wheels++;
        c->wheel_code = e->code;
        c->wheel_x = e->x;
    }
    return false;
}

static const KitClassTable counter_class = {KIT_OBJECT_V2, "Counter", sizeof(Counter), 0, 0, 0, 0, counter_draw,
                                            counter_event, 0,         0};

static KitObject *counter(uint32_t role)
{
    KitObject *o = kit_create("Counter", 0, 0, 0);
    if (o) {
        o->flags = role;
    }
    return o;
}

static uint32_t motion(int32_t x, int32_t y)
{
    return 0x02000000u | (uint32_t)y << 10 | (uint32_t)x;
}

/* Steps the window for ms milliseconds of the clock. */
static void run_for(KitWindow *kw, uint32_t ms)
{
    uint32_t start = TimeMs();
    while (TimeMs() - start < ms) {
        kit_window_step(kw);
        TaskSleep(10);
    }
}

static int count_in(KitWindow *kw, uint8_t value, KitRect r)
{
    GuiWindow *g = kit_window_gui(kw);
    uint8_t *pixels = gui_pixels(g);
    int n = 0;
    for (int32_t y = r.y; y < r.y + r.h; y++) {
        for (int32_t x = r.x; x < r.x + r.w; x++) {
            n += pixels[y * g->width + x] == value;
        }
    }
    return n;
}

static KitWindow *opened(const char *name)
{
    KitWindow *kw = kit_window_open("Kit window", W, H, MIN_W, MIN_H);
    if (!kw) {
        report(name, false, "kit_window_open");
    }
    /* The checks read the writable page, which holds the image only in pixels. */
    kit_window_draw_mode(kw, KIT_DRAW_PIXELS);
    return kw;
}

/* A synthetic resize event gives the window an image of the new size and places the Split again,
 * keeping its proportion. */
static void check_window_relayout(void)
{
    KitWindow *kw = opened("window_relayout");
    if (!kw) {
        return;
    }
    KitObject *split = kit_create("Split", 0, 0, 0);
    KitObject *a = counter(KIT_ROLE_GO);
    KitObject *b = counter(KIT_ROLE_STOP);
    kit_split_set(split, a, b, false, 500);
    kit_window_root(kw, split);
    bool ok = b->area.x + b->area.w == W && a->area.w == (W - 4) / 2;
    ok = ok && kit_window_input(kw, 0x0B000000u | 320u << 11 | 480u) == 0;
    kit_window_step(kw);
    GuiWindow *g = kit_window_gui(kw);
    ok = ok && g->width == 480 && g->height == 320 && split->area.w == 480 && split->area.h == 320;
    ok = ok && b->area.x + b->area.w == 480 && a->area.w == (480 - 4) / 2 && b->area.h == 320;
    ok = ok && count_in(kw, kit_window_theme(kw)->role[KIT_ROLE_STOP], (KitRect){470, 310, 10, 10}) == 100;
    kit_window_close(kw);
    report("window_relayout", ok, "image or layout after a resize event");
}

/* A bar's tooltip is drawn on the host's overlay, over the sibling below the bar, and goes when
 * the pointer moves onto that sibling. Timer ticks reach every child of the root. */
static void check_window_overlay(void)
{
    KitWindow *kw = opened("window_overlay");
    if (!kw) {
        return;
    }
    KitObject *stack = kit_create("Stack", 0, 0, 0);
    KitObject *bar = kit_create("IconBar", 0, 0, 0);
    KitObject *below = counter(KIT_ROLE_PANE);
    KitValue column = {KIT_VALUE_INT, 1, 0};
    const struct KitTheme *t = kit_window_theme(kw);
    KitRect tip = {22, 30, 60, 16};

    kit_set(stack, KIT_PROP_VERTICAL, &column);
    kit_iconbar_add(bar, KIT_ICON_RUN, 5, "Run (F5)");
    kit_stack_add(stack, bar, 26);
    kit_stack_add(stack, below, 0);
    kit_window_root(kw, stack);
    kit_window_input(kw, motion(10, 10));
    run_for(kw, 700);
    bool distinct = t->role[KIT_ROLE_CHIP] != t->role[KIT_ROLE_PANE];
    bool shown = count_in(kw, t->role[KIT_ROLE_CHIP], tip) > 0;
    kit_window_input(kw, motion(200, 150));
    kit_window_step(kw);
    bool gone = count_in(kw, t->role[KIT_ROLE_CHIP], tip) == 0;
    bool ticked = ((Counter *)below)->timers >= 2;
    kit_window_close(kw);
    report("window_overlay", distinct && shown, "tooltip under the sibling or theme roles alike");
    report("window_leave", gone, "tooltip left after the pointer moved to the sibling");
    report("window_timer", ticked, "no timer ticks reached the root's children");
}

/* Wheel words reach the object under the pointer as signed notches. */
static void check_window_wheel(void)
{
    KitWindow *kw = opened("window_wheel");
    if (!kw) {
        return;
    }
    KitObject *stack = kit_create("Stack", 0, 0, 0);
    KitObject *a = counter(KIT_ROLE_GO);
    KitObject *b = counter(KIT_ROLE_STOP);
    kit_stack_add(stack, a, 0);
    kit_stack_add(stack, b, 0);
    kit_window_root(kw, stack);
    kit_window_input(kw, motion(300, 50));
    kit_window_input(kw, 0x03010006u);
    kit_window_input(kw, 0x03000006u);
    bool ok = ((Counter *)b)->wheels == 1 && ((Counter *)b)->wheel_code == 1u && ((Counter *)b)->wheel_x == 300;
    kit_window_input(kw, 0x03010007u);
    kit_window_input(kw, 0x03000007u);
    ok = ok && ((Counter *)b)->wheels == 2 && ((Counter *)b)->wheel_code == (uint32_t)-1;
    ok = ok && ((Counter *)a)->wheels == 0;
    kit_window_close(kw);
    report("window_wheel", ok, "wheel notches or their target");
}

/* Paints its area in the role in its flags. A character sets the role to the character's code and,
 * as an editor marks the cell it typed in, damages a 10 by 10 square at 20, 20 and says so. It
 * takes a close request and keeps its window. */
static KitWindow *scoped_host;

static bool scoped_event(KitObject *self, const KitEvent *e)
{
    if (e->kind == KIT_EV_CLOSE) {
        return true;
    }
    if (e->kind != KIT_EV_CHAR) {
        return false;
    }
    self->flags = e->code;
    kit_window_damage(scoped_host, (KitRect){20, 20, 10, 10});
    kit_window_scoped(scoped_host);
    return true;
}

static const KitClassTable scoped_class = {KIT_OBJECT_V2, "Scoped", sizeof(KitObject), 0, 0, 0, 0, counter_draw,
                                           scoped_event,  0,        0};

/* An event whose handler damaged what it changed redraws only that: the square takes the new role
 * and the rest of the window keeps the old. Two rectangles far apart are drawn without the pixels
 * between them. */
static void check_window_scoped(void)
{
    KitWindow *kw = opened("window_scoped");
    if (!kw || !kit_register(&scoped_class)) {
        report("window_scoped", false, "scoped class");
        return;
    }
    const struct KitTheme *t = kit_window_theme(kw);
    KitObject *o = kit_create("Scoped", 0, 0, 0);
    o->flags = KIT_ROLE_GO;
    scoped_host = kw;
    kit_window_root(kw, o);
    kit_window_step(kw);
    kit_window_input(kw, 0x07000000u | KIT_ROLE_STOP);
    kit_window_step(kw);
    uint8_t go = t->role[KIT_ROLE_GO];
    uint8_t stop = t->role[KIT_ROLE_STOP];
    bool ok = go != stop && count_in(kw, stop, (KitRect){20, 20, 10, 10}) == 100 &&
              count_in(kw, go, (KitRect){0, 0, W, 20}) == W * 20;
    o->flags = KIT_ROLE_PANE;
    kit_window_damage(kw, (KitRect){0, 0, 4, 4});
    kit_window_damage(kw, (KitRect){W - 4, H - 4, 4, 4});
    kit_window_step(kw);
    uint8_t pane = t->role[KIT_ROLE_PANE];
    ok = ok && count_in(kw, pane, (KitRect){0, 0, 4, 4}) == 16 && count_in(kw, pane, (KitRect){W - 4, H - 4, 4, 4}) == 16;
    ok = ok && count_in(kw, pane, (KitRect){100, 100, 100, 100}) == 0;
    report("window_scoped", ok, "scoped or separate damage redrew more or less than it marked");
    kit_window_input(kw, 0x0D000000u);
    bool kept = kit_window_step(kw) == 0;
    kit_window_close(kw);
    kw = opened("window_close");
    if (!kw) {
        return;
    }
    kit_window_root(kw, counter(KIT_ROLE_GO));
    kit_window_input(kw, 0x0D000000u);
    bool closes = kit_window_step(kw) == KERR_NOT_FOUND && kit_window_step(kw) == KERR_NOT_FOUND;
    kit_window_close(kw);
    report("window_close", kept && closes, "a close request a root takes or leaves to the host");
}

/* The desktop's expose word redraws the whole window, here a root whose role changed without
 * damage, and reaches no object. */
static void check_window_expose(void)
{
    KitWindow *kw = opened("window_expose");
    if (!kw) {
        return;
    }
    KitObject *o = counter(KIT_ROLE_GO);
    kit_window_root(kw, o);
    kit_window_step(kw);
    o->flags = KIT_ROLE_STOP;
    kit_window_step(kw);
    uint8_t stop = kit_window_theme(kw)->role[KIT_ROLE_STOP];
    bool before = count_in(kw, stop, (KitRect){0, 0, W, H}) == 0;
    kit_window_input(kw, 0x0F000000u);
    kit_window_step(kw);
    bool ok = before && count_in(kw, stop, (KitRect){0, 0, W, H}) == W * H && ((Counter *)o)->wheels == 0;
    kit_window_close(kw);
    report("window_expose", ok, "an expose did not redraw the whole window");
}

/* A theme switch whose event the window never sees, taken from its port here, still reaches the
 * window within a few timer ticks: it compares the theme's stamp and reloads WORK's roles. */
int check_theme_poll(void)
{
    KitWindow *kw = opened("theme_poll");
    uint32_t word = 0;
    if (!kw) {
        return 1;
    }
    kit_window_root(kw, kit_create("Stack", 0, 0, 0));
    kit_window_step(kw);
    uint32_t stamp = kit_window_theme(kw)->stamp;
    Print("POLL READY\n");
    bool missed = false;
    for (int i = 0; i < 3000 && !missed; i++) {
        int32_t got = gui_poll(kit_window_gui(kw), &word);
        missed = got > 0 && word == 0x0C000000u;
        if (got <= 0) {
            TaskSleep(10);
        }
    }
    run_for(kw, 700);
    const struct KitTheme *t = kit_window_theme(kw);
    bool ok = missed && t->stamp != stamp && t->role[KIT_ROLE_FACE] == 0 && t->role[KIT_ROLE_INK] == 15;
    report("theme_poll", ok, "a missed theme event was not recovered");
    kit_window_close(kw);
    return 0;
}

int check_window(void)
{
    if (!kit_register(&counter_class)) {
        report("window_relayout", false, "counter class");
        return 1;
    }
    check_window_relayout();
    check_window_overlay();
    check_window_wheel();
    check_window_scoped();
    check_window_expose();
    check_damage();
    check_scroll();
    check_popup();
    check_record();
    check_lists();
    Print("WINDOW DONE\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
