/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <stdlib.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* Partial redraws on the V2 desktop. A 400 x 304 window holds a column of a toolbar, a Split of a
 * Tree and an overflowing List, and a Sentinel strip at the bottom that counts its draws. Each
 * event of a script is fed and the window stepped; the image is kept, the whole window damaged and
 * stepped again, and the image above the strip must not change: what the event redrew is what a
 * full redraw draws. None of the events reaches the strip, so its count must not grow. A List
 * whose owner says nothing of what a notify changed redraws everything, strip included. */

#define W 400
#define H 304
#define STRIP_Y 288
#define DOWN_KEY 81
#define BAR_ICON_Y 13

typedef struct {
    KitObject base;
    int32_t draws;
} Sentinel;

static void sentinel_draw(KitObject *self, KitCanvas *canvas)
{
    ((Sentinel *)self)->draws++;
    kit_fill(canvas, self->area, KIT_ROLE_GO);
}

static const KitClassTable sentinel_class = {KIT_OBJECT_V1, "Sentinel", sizeof(Sentinel), 0, 0, 0, 0,
                                             sentinel_draw, 0,          0,                0};

static bool owner_claims; /* the List's owner marks the list as what a notify changed */

static void list_note(KitObject *object, uint32_t what, int32_t command, void *owner)
{
    (void)what;
    (void)command;
    (void)owner;
    if (owner_claims) {
        kit_damage(object->area);
    }
}

typedef struct {
    KitWindow *kw;
    Sentinel *strip;
    uint8_t *kept;
    bool exact;
    bool contained;
    bool tipped; /* the tooltip showed under the bar */
} Damage;

static uint32_t motion(int32_t x, int32_t y)
{
    return 0x02000000u | (uint32_t)y << 10 | (uint32_t)x;
}

static uint32_t button(uint32_t code, bool pressed)
{
    return 0x03000000u | (pressed ? 0x10000u : 0) | code;
}

/* Steps the window after events: the strip must not have been drawn, and a full redraw must leave
 * the image above it as the step drew it. */
static void after(Damage *d, int32_t draws)
{
    GuiWindow *g = kit_window_gui(d->kw);
    size_t above = (size_t)W * STRIP_Y;

    kit_window_step(d->kw);
    d->contained = d->contained && d->strip->draws == draws;
    memcpy(d->kept, gui_pixels(g), above);
    kit_window_damage(d->kw, (KitRect){0, 0, W, H});
    kit_window_step(d->kw);
    d->exact = d->exact && memcmp(d->kept, gui_pixels(g), above) == 0;
}

static void feed(Damage *d, const uint32_t *words, int32_t count)
{
    int32_t draws = d->strip->draws;
    for (int32_t i = 0; i < count; i++) {
        kit_window_input(d->kw, words[i]);
    }
    after(d, draws);
}

/* The tooltip shows after two 250 ms ticks with the pointer still on a button, in the chip role
 * under the bar. */
static void linger(Damage *d)
{
    int32_t draws = d->strip->draws;
    uint32_t start = TimeMs();
    while (TimeMs() - start < 700) {
        kit_window_step(d->kw);
        TaskSleep(10);
    }
    after(d, draws);
    GuiWindow *g = kit_window_gui(d->kw);
    uint8_t chip = kit_window_theme(d->kw)->role[KIT_ROLE_CHIP];
    const uint8_t *p = gui_pixels(g);
    for (int32_t i = W * 26; i < W * 60 && !d->tipped; i++) {
        d->tipped = p[i] == chip;
    }
}

static KitObject *layout(Damage *d, KitObject *list)
{
    KitObject *column = kit_create("Stack", 0, 0, 0);
    KitObject *bar = kit_create("IconBar", 0, 0, 0);
    KitObject *tree = kit_create("Tree", 0, 0, 0);
    KitObject *split = kit_create("Split", 0, 0, 0);
    KitValue vertical = {KIT_VALUE_INT, 1, 0};
    char text[8] = "Item 00";

    kit_set(column, KIT_PROP_VERTICAL, &vertical);
    kit_iconbar_add(bar, KIT_ICON_NEW, 1, "New");
    kit_iconbar_add(bar, KIT_ICON_OPEN, 2, "Open");
    int32_t root = kit_tree_add(tree, -1, "Root", KIT_ICON_FOLDER, 0);
    for (int32_t i = 0; i < 3; i++) {
        kit_tree_add(tree, root, "Leaf", KIT_ICON_FILE, i + 1);
    }
    for (int32_t i = 0; i < 40; i++) {
        text[5] = (char)('0' + i / 10);
        text[6] = (char)('0' + i % 10);
        kit_list_add(list, text, KIT_ICON_FILE);
    }
    kit_split_set(split, tree, list, false, 400);
    d->strip = (Sentinel *)kit_create("Sentinel", 0, 0, 0);
    kit_stack_add(column, bar, 26);
    kit_stack_add(column, split, 0);
    kit_stack_add(column, &d->strip->base, H - STRIP_Y);
    return column;
}

/* Hover, tooltip, tree selection, expansion and keys, the list's wheel, press and bar, and the
 * split's divider. The divider sits at x 158 to 161 and the list's bar at its right edge. */
static void script(Damage *d)
{
    const uint32_t hover[] = {motion(14, BAR_ICON_Y)};
    const uint32_t nudge[] = {motion(16, BAR_ICON_Y + 1)};
    const uint32_t next[] = {motion(38, BAR_ICON_Y)};
    const uint32_t away[] = {motion(80, 100)};
    const uint32_t select[] = {motion(40, 34), button(1, true), button(1, false)};
    const uint32_t expand[] = {motion(8, 34), button(1, true), button(1, false)};
    const uint32_t key[] = {0x01010000u | DOWN_KEY, DOWN_KEY | 0x01000000u};
    const uint32_t wheel[] = {motion(250, 100), button(7, true), button(7, false)};
    const uint32_t row[] = {motion(250, 60), button(1, true), button(1, false)};
    const uint32_t bar[] = {motion(392, 60), button(1, true), motion(392, 160), button(1, false)};
    const uint32_t divider[] = {motion(160, 150), button(1, true), motion(200, 150), button(1, false)};

    feed(d, hover, 1);
    feed(d, nudge, 1);
    linger(d);
    feed(d, next, 1);
    feed(d, away, 1);
    feed(d, select, 3);
    feed(d, expand, 3);
    feed(d, key, 2);
    feed(d, wheel, 3);
    feed(d, row, 3);
    feed(d, bar, 4);
    feed(d, divider, 4);
}

/* A notify whose owner marks nothing redraws the whole window; one whose owner marks the list
 * redraws the list alone. */
static bool owner_rule(Damage *d)
{
    const uint32_t row[] = {motion(300, 80), button(1, true), button(1, false)};
    const uint32_t other[] = {motion(300, 112), button(1, true), button(1, false)};
    int32_t draws = d->strip->draws;

    owner_claims = false;
    for (int32_t i = 0; i < 3; i++) {
        kit_window_input(d->kw, row[i]);
    }
    kit_window_step(d->kw);
    bool whole = d->strip->draws > draws;
    owner_claims = true;
    bool contained = d->contained;
    feed(d, other, 3);
    bool scoped = d->contained;
    d->contained = contained;
    return whole && scoped;
}

void check_damage(void)
{
    Damage d = {0, 0, malloc((size_t)W * STRIP_Y), true, true, false};
    if (!d.kept || !kit_register(&sentinel_class)) {
        report("damage_exact", false, "sentinel class or buffer");
        return;
    }
    d.kw = kit_window_open("Kit damage", W, H, 320, 200);
    if (!d.kw) {
        report("damage_exact", false, "kit_window_open");
        return;
    }
    /* The checks read the writable page, which holds the image only in pixels. */
    kit_window_draw_mode(d.kw, KIT_DRAW_PIXELS);
    owner_claims = true;
    kit_window_root(d.kw, layout(&d, kit_create("List", list_note, 0, 0)));
    kit_window_step(d.kw);
    script(&d);
    report("damage_exact", d.exact && d.tipped, "a partial redraw drew other than a full one, or no tooltip");
    report("damage_contained", d.contained, "an event redrew the strip it never reached");
    report("damage_owner", owner_rule(&d), "an owner's silent notify did not redraw all, or its mark did");
    kit_window_close(d.kw);
    free(d.kept);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
