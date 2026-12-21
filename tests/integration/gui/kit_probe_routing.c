/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* Pointer routing through containers on an in-memory canvas: the leave signal, hit tests that use
 * the event's own position, and the wheel's event words. */

#define CW 200
#define CH 120
#define BASE 10

static uint8_t pixels[CW * CH];
static struct KitTheme theme;

static KitCanvas canvas(void)
{
    for (int i = 0; i < KIT_ROLES; i++) {
        theme.role[i] = (uint8_t)(BASE + i);
    }
    memset(pixels, 0, sizeof pixels);
    KitCanvas c = {pixels, CW, CH, {0, 0, CW, CH}, &theme, 0};
    return c;
}

static int count_in(uint8_t value, KitRect r)
{
    int n = 0;
    for (int32_t y = r.y; y < r.y + r.h; y++) {
        for (int32_t x = r.x; x < r.x + r.w; x++) {
            n += pixels[y * CW + x] == value;
        }
    }
    return n;
}

static void send(KitObject *o, KitEventKind kind, int32_t x, int32_t y, bool pressed)
{
    KitEvent e = {kind, x, y, kind == KIT_EV_BUTTON ? 1u : 0u, pressed};
    kit_event(o, &e);
}

/* A probe class that counts the presses and the characters it gets. */
typedef struct {
    KitObject base;
    int32_t presses;
    int32_t chars;
} Tally;

static bool tally_event(KitObject *self, const KitEvent *e)
{
    if (e->kind == KIT_EV_BUTTON && e->pressed) {
        ((Tally *)self)->presses++;
    }
    if (e->kind == KIT_EV_CHAR) {
        ((Tally *)self)->chars++;
    }
    return true;
}

static const KitClassTable tally_class = {KIT_OBJECT_V1, "Tally", sizeof(Tally), 0, 0, 0, 0, 0, tally_event, 0, 0};

/* A probe class that notes its destruction and counts the events that reach an object outside any
 * container (id OUTSIDE): flags holds its id, gone the id destroyed last. */
#define OUTSIDE 3u
static uint32_t gone;
static int stray;

static void spy_destroy(KitObject *self)
{
    gone = self->flags;
}

static bool spy_event(KitObject *self, const KitEvent *e)
{
    (void)e;
    stray += self->flags == OUTSIDE;
    return false;
}

static const KitClassTable spy_class = {KIT_OBJECT_V1, "Spy", sizeof(KitObject), 0, spy_destroy, 0, 0, 0,
                                        spy_event,     0,     0};

static KitObject *spy(uint32_t id)
{
    KitObject *o = kit_create("Spy", 0, 0, 0);
    if (o) {
        o->flags = id;
    }
    return o;
}

/* Replacing the hovered side of a Split destroys it, and the next object made of its size takes its
 * memory. A Split that still remembered the old side would send the next motion there. */
static void check_split_replace_hover(void)
{
    KitObject *split = kit_create("Split", 0, 0, 0);
    KitObject *b = kit_create("Tally", 0, 0, 0);

    kit_split_set(split, spy(1), b, false, 500);
    kit_place(split, (KitRect){0, 0, 200, 40});
    send(split, KIT_EV_MOTION, 20, 10, false);
    kit_split_set(split, spy(2), b, false, 500);
    KitObject *outside = spy(OUTSIDE);
    send(split, KIT_EV_MOTION, 150, 10, false);
    bool ok = gone == 1 && stray == 0;
    kit_destroy(split);
    kit_destroy(outside);
    report("split_replace_hover", ok, "an event reached the destroyed child's memory");
}

/* Hovering a bar button shows its tooltip after two ticks; moving onto the sibling must hide it,
 * though the bar itself gets no motion inside its area. */
static void check_pointer_leave(void)
{
    KitObject *stack = kit_create("Stack", 0, 0, 0);
    KitObject *bar = kit_create("IconBar", 0, 0, 0);
    KitEvent tick = {KIT_EV_TIMER, 0, 0, 0, false};
    KitRect under = {0, 26, 100, CH - 26};
    KitCanvas c = canvas();

    kit_iconbar_add(bar, KIT_ICON_RUN, 5, "Run (F5)");
    kit_stack_add(stack, bar, 100);
    kit_stack_add(stack, kit_create("Label", 0, 0, 0), 0);
    kit_place(stack, (KitRect){0, 0, CW, CH});
    send(stack, KIT_EV_MOTION, 10, 10, false);
    kit_event(stack, &tick);
    kit_event(stack, &tick);
    kit_draw(stack, &c);
    bool ok = count_in((uint8_t)(BASE + KIT_ROLE_CHIP), under) > 0;
    send(stack, KIT_EV_MOTION, 150, 10, false);
    c = canvas();
    kit_draw(stack, &c);
    ok = ok && count_in((uint8_t)(BASE + KIT_ROLE_CHIP), under) == 0;
    kit_destroy(stack);
    report("pointer_leave", ok, "tooltip not shown, or still shown after leaving the bar");
}

/* A relayout moves a nested container under the pointer with no motion after it: the press goes
 * by its own position to the child now there. */
static void check_press_after_relayout(void)
{
    KitObject *outer = kit_create("Stack", 0, 0, 0);
    KitObject *inner = kit_create("Stack", 0, 0, 0);
    KitObject *a = kit_create("Tally", 0, 0, 0);
    KitObject *b = kit_create("Tally", 0, 0, 0);

    kit_stack_add(inner, a, 0);
    kit_stack_add(inner, b, 0);
    kit_stack_add(outer, inner, 0);
    kit_stack_add(outer, kit_create("Tally", 0, 0, 0), 0);
    kit_place(outer, (KitRect){0, 0, 200, 40});
    send(outer, KIT_EV_MOTION, 30, 10, false);
    kit_place(outer, (KitRect){0, 0, 400, 40});
    send(outer, KIT_EV_BUTTON, 150, 10, true);
    send(outer, KIT_EV_BUTTON, 150, 10, false);
    bool ok = ((Tally *)a)->presses == 0 && ((Tally *)b)->presses == 1;
    kit_destroy(outer);
    report("press_after_relayout", ok, "the press went by a stale pointer");
}

/* Buttons 6 and 7 are the wheel's notches up and down, each a press and a release. */
static void check_decode_wheel(void)
{
    KitEvent e;
    bool ok = kit_decode(0x03010006u, &e) && e.kind == KIT_EV_WHEEL && e.code == 1u;
    ok = ok && kit_decode(0x03010007u, &e) && e.kind == KIT_EV_WHEEL && e.code == (uint32_t)-1;
    ok = ok && !kit_decode(0x03000006u, &e) && !kit_decode(0x03000007u, &e);
    ok = ok && kit_decode(0x03010001u, &e) && e.kind == KIT_EV_BUTTON;
    report("decode_wheel", ok, "wheel words");
}

/* KIT_PROP_FOCUS sends the keys down a Stack, a Split and a Tabs to the object named, where they
 * would otherwise go to each container's first child, and refuses an object none of them holds. */
static void check_focus_set(void)
{
    KitObject *stack = kit_create("Stack", 0, 0, 0);
    KitObject *split = kit_create("Split", 0, 0, 0);
    KitObject *tabs = kit_create("Tabs", 0, 0, 0);
    KitObject *a = kit_create("Tally", 0, 0, 0);
    KitObject *b = kit_create("Tally", 0, 0, 0);
    KitObject *c = kit_create("Tally", 0, 0, 0);
    KitObject *stranger = kit_create("Tally", 0, 0, 0);
    KitValue v = {KIT_VALUE_OBJECT, 0, 0, tabs};
    kit_tabs_add(tabs, "C", c, false);
    kit_split_set(split, b, tabs, false, 500);
    kit_stack_add(stack, a, 0);
    kit_stack_add(stack, split, 0);
    kit_place(stack, (KitRect){0, 0, CW, CH});
    send(stack, KIT_EV_CHAR, 0, 0, false);
    bool ok = ((Tally *)a)->chars == 1 && kit_set(stack, KIT_PROP_FOCUS, &v) == 0;
    send(stack, KIT_EV_CHAR, 0, 0, false);
    ok = ok && ((Tally *)c)->chars == 1;
    v.object = b;
    ok = ok && kit_set(stack, KIT_PROP_FOCUS, &v) == 0;
    send(stack, KIT_EV_CHAR, 0, 0, false);
    ok = ok && ((Tally *)b)->chars == 1;
    v.object = stranger;
    ok = ok && kit_set(stack, KIT_PROP_FOCUS, &v) == KIT_NO_PROPERTY;
    send(stack, KIT_EV_CHAR, 0, 0, false);
    ok = ok && ((Tally *)b)->chars == 2 && ((Tally *)a)->chars == 1;
    kit_destroy(stack);
    kit_destroy(stranger);
    report("focus_set", ok, "the keys after KIT_PROP_FOCUS");
}

void check_routing(void)
{
    if (!kit_register(&tally_class) || !kit_register(&spy_class)) {
        report("pointer_leave", false, "tally class");
        return;
    }
    check_pointer_leave();
    check_press_after_relayout();
    check_decode_wheel();
    check_split_replace_hover();
    check_focus_set();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
