/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include <cons32.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* Stack, Split and Tabs on an in-memory canvas, holding Leaf children that fill their area with the
 * role in their flags and count the events they get. */

typedef struct {
    KitObject base;
    int32_t drawn;
    int32_t events;
    int32_t last_x;
} Leaf;

static int leaves_destroyed;

static void leaf_destroy(KitObject *self)
{
    (void)self;
    leaves_destroyed++;
}

static void leaf_draw(KitObject *self, KitCanvas *canvas)
{
    ((Leaf *)self)->drawn++;
    kit_fill(canvas, self->area, (uint8_t)self->flags);
}

static bool leaf_event(KitObject *self, const KitEvent *event)
{
    Leaf *leaf = (Leaf *)self;
    leaf->events++;
    leaf->last_x = event->x;
    return true;
}

static const KitClassTable leaf_class = {KIT_OBJECT_V1, "Leaf",   sizeof(Leaf), 0, leaf_destroy, 0, 0,
                                         leaf_draw,     leaf_event, 0,            0};

static KitObject *leaf(uint32_t role)
{
    KitObject *o = kit_create("Leaf", 0, 0, 0);
    if (o) {
        o->flags = role;
    }
    return o;
}

#define CW 256
#define CH 64
static uint8_t pixels[CW * CH];
static struct KitTheme theme;

static KitCanvas canvas(uint8_t base)
{
    for (int i = 0; i < KIT_ROLES; i++) {
        theme.role[i] = (uint8_t)(base + i);
    }
    memset(pixels, 0, sizeof pixels);
    KitCanvas c = {pixels, CW, CH, {0, 0, CW, CH}, &theme};
    return c;
}

static KitObject *stack_of(KitObject *a, KitObject *b, int32_t fixed_a, bool vertical)
{
    KitObject *s = kit_create("Stack", 0, 0, 0);
    KitValue v = {KIT_VALUE_INT, vertical, 0};
    kit_set(s, KIT_PROP_VERTICAL, &v);
    kit_stack_add(s, a, fixed_a);
    kit_stack_add(s, b, 0);
    return s;
}

static void check_stack_layout(void)
{
    KitObject *a = leaf(KIT_ROLE_GO);
    KitObject *b = leaf(KIT_ROLE_STOP);
    KitObject *s = stack_of(a, b, 20, false);
    kit_place(s, (KitRect){0, 0, 100, 30});
    bool ok = a->area.x == 0 && a->area.w == 20 && b->area.x == 20 && b->area.w == 80 && b->area.h == 30;
    KitValue v = {KIT_VALUE_INT, 1, 0};
    kit_set(s, KIT_PROP_VERTICAL, &v);
    kit_place(s, (KitRect){0, 0, 30, 100});
    ok = ok && a->area.y == 0 && a->area.h == 20 && b->area.y == 20 && b->area.h == 80 && b->area.w == 30;
    int before = leaves_destroyed;
    kit_destroy(s);
    ok = ok && leaves_destroyed == before + 2;
    report("stack_layout", ok, "row or column sizes, or children kept after destroy");
}

static KitObject *split_of(KitObject **a, KitObject **b)
{
    KitObject *s = kit_create("Split", 0, 0, 0);
    *a = leaf(KIT_ROLE_GO);
    *b = leaf(KIT_ROLE_STOP);
    kit_split_set(s, *a, *b, false, 500);
    return s;
}

static void check_split_ratio(void)
{
    KitObject *a;
    KitObject *b;
    KitObject *s = split_of(&a, &b);
    kit_place(s, (KitRect){0, 0, 204, 40});
    bool ok = a->area.w == 100 && b->area.x == 104 && b->area.w == 100;
    kit_place(s, (KitRect){0, 0, 404, 40});
    ok = ok && a->area.w == 200 && b->area.x == 204 && b->area.w == 200;
    kit_destroy(s);
    report("split_ratio", ok, "100 | 4 | 100 then 200 | 4 | 200");
}

static KitEvent motion(int32_t x, int32_t y)
{
    KitEvent e = {KIT_EV_MOTION, x, y, 0, false};
    return e;
}

/* A button event carries the pointer's position, as the window host stamps it. */
static KitEvent button(int32_t x, int32_t y, bool pressed)
{
    KitEvent e = {KIT_EV_BUTTON, x, y, 1, pressed};
    return e;
}

static void check_split_min(void)
{
    KitObject *a;
    KitObject *b;
    KitObject *s = split_of(&a, &b);
    kit_place(s, (KitRect){0, 0, 204, 40});
    KitEvent over = motion(101, 5);
    KitEvent down = button(101, 5, true);
    KitEvent up = button(60, 5, false);
    KitEvent drag = motion(10, 5);
    kit_event(s, &over);
    bool ok = kit_event(s, &down);
    kit_event(s, &drag);
    ok = ok && a->area.w == 48 && b->area.x == 52 && b->area.w == 152;
    drag = motion(250, 5);
    kit_event(s, &drag);
    ok = ok && a->area.w == 152 && b->area.w == 48;
    drag = motion(60, 5);
    kit_event(s, &drag);
    kit_event(s, &up);
    drag = motion(150, 5);
    kit_event(s, &drag);
    ok = ok && a->area.w == 59 && ((Leaf *)a)->events == 0 && ((Leaf *)b)->events == 1;
    kit_destroy(s);
    report("split_min", ok, "minimum width, or drag not captured");
}

static int notified;
static int32_t notified_command;

static void note(KitObject *o, uint32_t what, int32_t command, void *owner)
{
    (void)o;
    (void)owner;
    notified = (int)what;
    notified_command = command;
}

static KitObject *tabs_of(KitObject **a, KitObject **b, bool closable)
{
    KitObject *t = kit_create("Tabs", note, 0, 9);
    *a = leaf(KIT_ROLE_GO);
    *b = leaf(KIT_ROLE_STOP);
    kit_tabs_add(t, "one", *a, closable);
    kit_tabs_add(t, "two", *b, closable);
    kit_place(t, (KitRect){0, 0, 200, 60});
    return t;
}

static void click(KitObject *t, int32_t x, int32_t y)
{
    KitEvent at = motion(x, y);
    KitEvent down = button(x, y, true);
    KitEvent up = button(x, y, false);
    kit_event(t, &at);
    kit_event(t, &down);
    kit_event(t, &up);
}

static void check_tabs_switch(void)
{
    KitObject *a;
    KitObject *b;
    KitObject *t = tabs_of(&a, &b, false);
    KitCanvas c = canvas(10);
    kit_draw(t, &c);
    bool ok = ((Leaf *)a)->drawn == 1 && ((Leaf *)b)->drawn == 0;
    notified = 0;
    click(t, 8 + 3 * KIT_GLYPH_W + 8 + 10, 5);
    ok = ok && notified == KIT_SELECTED && notified_command == 1;
    c = canvas(10);
    kit_draw(t, &c);
    ok = ok && ((Leaf *)a)->drawn == 1 && ((Leaf *)b)->drawn == 1;
    KitValue v;
    ok = ok && kit_get(t, KIT_PROP_SELECTED, &v) == 0 && v.number == 1 && b->area.y == 22;
    kit_destroy(t);
    report("tabs_switch", ok, "selection, notification or drawing");
}

static void check_tabs_close(void)
{
    KitObject *a;
    KitObject *b;
    KitObject *t = tabs_of(&a, &b, true);
    int before = leaves_destroyed;
    /* "one" is 8 + 24 + 4 + 16 + 4 = 56 wide; its close box is the 16 pixels before the last 4. */
    notified = 0;
    click(t, 56 - 4 - 8, 11);
    bool ok = notified == KIT_CLOSED && notified_command == 0 && leaves_destroyed == before;
    kit_tabs_remove(t, 0);
    KitValue v;
    ok = ok && leaves_destroyed == before + 1 && kit_get(t, KIT_PROP_SELECTED, &v) == 0 && v.number == 0;
    ok = ok && b->area.y == 22 && b->area.h == 38;
    kit_destroy(t);
    report("tabs_close", ok, "close notification or removal");
}

static KitObject *tabs_three(KitObject *kid[3])
{
    KitObject *t = kit_create("Tabs", note, 0, 9);
    for (int i = 0; i < 3; i++) {
        kid[i] = leaf(KIT_ROLE_GO + i);
        kit_tabs_add(t, "t", kid[i], true);
    }
    kit_place(t, (KitRect){0, 0, 200, 60});
    return t;
}

static int selected_of(KitObject *t)
{
    KitValue v;
    return kit_get(t, KIT_PROP_SELECTED, &v) == 0 ? v.number : -99;
}

/* Draws and returns how many of the kids were drawn, as a bitmask. */
static int drawn_mask(KitObject *t, KitObject *const *kid, int n)
{
    int mask = 0;
    for (int i = 0; i < n; i++) {
        ((Leaf *)kid[i])->drawn = 0;
    }
    KitCanvas c = canvas(10);
    kit_draw(t, &c);
    for (int i = 0; i < n; i++) {
        mask |= ((Leaf *)kid[i])->drawn ? 1 << i : 0;
    }
    return mask;
}

static void check_tabs_remove_cases(void)
{
    KitObject *kid[3];
    KitObject *t = tabs_three(kid);
    kit_tabs_select(t, 1);
    notified = 0;
    kit_tabs_remove(t, 0);
    bool ok = selected_of(t) == 0 && notified == 0 && drawn_mask(t, kid + 1, 2) == 1;
    kit_tabs_select(t, 1);
    notified = 0;
    kit_tabs_remove(t, 1);
    ok = ok && selected_of(t) == 0 && notified == KIT_SELECTED && notified_command == 0 &&
         drawn_mask(t, kid + 1, 1) == 1;
    notified = 0;
    kit_tabs_remove(t, 0);
    ok = ok && selected_of(t) == -1 && notified == 0;
    KitCanvas c = canvas(10);
    kit_draw(t, &c);
    KitObject *again = leaf(KIT_ROLE_ERROR);
    ok = ok && kit_tabs_add(t, "n", again, false) == 0 && selected_of(t) == 0 &&
         drawn_mask(t, &again, 1) == 1 && again->area.y == 22;
    kit_destroy(t);
    report("tabs_remove_cases", ok, "selection after removing before, last, only, then adding");
}

static void check_tabs_remove_last(void)
{
    KitObject *kid[3];
    KitObject *t = tabs_three(kid);
    kit_tabs_select(t, 2);
    notified = 0;
    kit_tabs_remove(t, 2);
    bool ok = selected_of(t) == 1 && notified == KIT_SELECTED && notified_command == 1 &&
              drawn_mask(t, kid, 2) == 2 && kid[1]->area.y == 22;
    kit_destroy(t);
    report("tabs_remove_last", ok, "clamp after removing the selected last tab");
}

static int count_outside(KitRect area)
{
    int n = 0;
    for (int i = 0; i < CW * CH; i++) {
        int x = i % CW;
        int y = i / CW;
        bool in = x >= area.x && y >= area.y && x < area.x + area.w && y < area.y + area.h;
        n += !in && pixels[i];
    }
    return n;
}

static void check_split_unset(void)
{
    KitObject *s = kit_create("Split", 0, 0, 0);
    kit_place(s, (KitRect){10, 10, 100, 40});
    KitCanvas c = canvas(10);
    kit_draw(s, &c);
    KitEvent over = motion(50, 20);
    KitEvent down = button(50, 20, true);
    KitEvent up = button(50, 20, false);
    KitEvent key = {KIT_EV_KEY, 0, 0, 'A', true};
    kit_event(s, &over);
    kit_event(s, &down);
    kit_event(s, &key);
    kit_event(s, &up);
    bool ok = count_outside((KitRect){10, 10, 100, 40}) == 0;
    kit_destroy(s);
    report("split_unset", ok, "crash or drawing outside before kit_split_set");
}

static void check_tabs_route(void)
{
    KitObject *a;
    KitObject *b;
    KitObject *t = tabs_of(&a, &b, false);
    click(t, 50, 40);
    KitEvent key = {KIT_EV_KEY, 0, 0, 'A', true};
    bool ok = ((Leaf *)a)->events == 3 && ((Leaf *)a)->last_x == 50 && kit_event(t, &key) &&
              ((Leaf *)a)->events == 4 && ((Leaf *)b)->events == 0;
    kit_destroy(t);
    report("tabs_route", ok, "pointer or key routing");
}

/* The roles' indices are held by the theme, never by a class: after the theme changes under the
 * same objects, a redraw leaves no pixel of an old index. */
static void check_theme_redraw(void)
{
    KitObject *a = leaf(KIT_ROLE_GO);
    KitObject *b = leaf(KIT_ROLE_STOP);
    KitObject *inner = stack_of(a, b, 30, true);
    KitObject *t = kit_create("Tabs", 0, 0, 0);
    kit_tabs_add(t, "one", inner, false);
    kit_place(t, (KitRect){0, 0, 120, 60});
    KitCanvas c = canvas(10);
    kit_draw(t, &c);
    theme.stamp = 1;
    c = canvas(100);
    theme.stamp = 2;
    kit_draw(t, &c);
    bool ok = true;
    bool saw_new = false;
    for (int i = 0; i < CW * CH; i++) {
        ok = ok && !(pixels[i] >= 10 && pixels[i] < 10 + KIT_ROLES);
        saw_new = saw_new || (pixels[i] >= 100 && pixels[i] < 100 + KIT_ROLES);
    }
    kit_destroy(t);
    report("theme_redraw", ok && saw_new, "old role indices after a theme change");
}

void check_containers(void)
{
    if (!kit_register(&leaf_class)) {
        report("stack_layout", false, "leaf class");
        return;
    }
    check_stack_layout();
    check_split_ratio();
    check_split_min();
    check_tabs_switch();
    check_tabs_close();
    check_tabs_remove_cases();
    check_tabs_remove_last();
    check_split_unset();
    check_tabs_route();
    check_theme_redraw();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
