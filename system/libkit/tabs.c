/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#include <string.h>

#define STRIP_H 22
#define LABEL_MAX 24
#define PAD 8
#define CLOSE_SIZE 16

typedef struct {
    KitObject base;
    KitPointer pointer;
    int32_t count;
    int32_t selected;
    bool strip_down;
    KitObject *child[KIT_MAX_CHILDREN];
    char label[KIT_MAX_CHILDREN][LABEL_MAX];
    bool closable[KIT_MAX_CHILDREN];
} KitTabs;

static void tabs_destroy(KitObject *self)
{
    KitTabs *t = (KitTabs *)self;

    for (int32_t i = 0; i < t->count; i++) {
        kit_destroy(t->child[i]);
    }
}

static int32_t tab_width(const KitTabs *t, int32_t i)
{
    int32_t w = PAD + (int32_t)strlen(t->label[i]) * KIT_GLYPH_W;

    return w + (t->closable[i] ? 4 + CLOSE_SIZE + 4 : PAD);
}

static KitRect tab_rect(const KitTabs *t, int32_t i)
{
    int32_t x = t->base.area.x;

    for (int32_t j = 0; j < i; j++) {
        x += tab_width(t, j);
    }
    return (KitRect){x, t->base.area.y, tab_width(t, i), STRIP_H};
}

static KitRect close_rect(const KitTabs *t, int32_t i)
{
    KitRect r = tab_rect(t, i);

    return (KitRect){r.x + r.w - 4 - CLOSE_SIZE, r.y + (STRIP_H - CLOSE_SIZE) / 2, CLOSE_SIZE, CLOSE_SIZE};
}

static KitRect content_rect(const KitTabs *t)
{
    KitRect a = t->base.area;

    return (KitRect){a.x, a.y + STRIP_H, a.w, a.h > STRIP_H ? a.h - STRIP_H : 0};
}

static void place_selected(KitTabs *t)
{
    if (t->selected >= 0 && t->selected < t->count) {
        kit_place(t->child[t->selected], content_rect(t));
    }
}

static void tabs_place(KitObject *self, KitRect area)
{
    (void)area;
    place_selected((KitTabs *)self);
}

static void tabs_measure(KitObject *self, KitSize *wanted)
{
    KitTabs *t = (KitTabs *)self;
    int32_t strip = 0;

    wanted->w = 0;
    wanted->h = 0;
    for (int32_t i = 0; i < t->count; i++) {
        KitSize w;
        kit_measure(t->child[i], &w);
        wanted->w = w.w > wanted->w ? w.w : wanted->w;
        wanted->h = w.h > wanted->h ? w.h : wanted->h;
        strip += tab_width(t, i);
    }
    wanted->w = strip > wanted->w ? strip : wanted->w;
    wanted->h += STRIP_H;
}

static void draw_tab(const KitTabs *t, KitCanvas *canvas, int32_t i)
{
    KitRect r = tab_rect(t, i);
    KitRect inner = {r.x + 1, r.y + 1, r.w - 2, r.h - 1};

    kit_bevel(canvas, r, true);
    kit_fill(canvas, inner, i == t->selected ? KIT_ROLE_CHIP : KIT_ROLE_BAR);
    kit_text(canvas, r.x + PAD, r.y + (STRIP_H - KIT_GLYPH_H) / 2, t->label[i], KIT_ROLE_INK,
             i == t->selected ? KIT_ROLE_CHIP : KIT_ROLE_BAR);
    if (t->closable[i]) {
        KitRect c = close_rect(t, i);
        kit_text(canvas, c.x + (c.w - KIT_GLYPH_W) / 2, c.y, "x", KIT_ROLE_INK,
                 i == t->selected ? KIT_ROLE_CHIP : KIT_ROLE_BAR);
    }
}

static void tabs_draw(KitObject *self, KitCanvas *canvas)
{
    KitTabs *t = (KitTabs *)self;
    KitRect a = self->area;

    kit_fill(canvas, (KitRect){a.x, a.y, a.w, STRIP_H}, KIT_ROLE_BAR);
    for (int32_t i = 0; i < t->count; i++) {
        draw_tab(t, canvas, i);
    }
    if (t->selected >= 0 && t->selected < t->count) {
        kit_draw_child(t->child[t->selected], canvas);
    }
}

/* The owner is told the tab's index, which the owner's own command could not carry. */
static void tell(KitTabs *t, uint32_t what, int32_t index)
{
    kit_notify_as(&t->base, what, index);
}

void kit_tabs_select(KitObject *tabs, int32_t index)
{
    KitTabs *t = (KitTabs *)tabs;

    if (!tabs || tabs->table != &kit_tabs_class || index < 0 || index >= t->count || index == t->selected) {
        return;
    }
    t->selected = index;
    t->pointer.grab = NULL;
    place_selected(t);
    tell(t, KIT_SELECTED, index);
}

static bool strip_press(KitTabs *t, int32_t x, int32_t y)
{
    for (int32_t i = 0; i < t->count; i++) {
        if (t->closable[i] && kit_inside(close_rect(t, i), x, y)) {
            tell(t, KIT_CLOSED, i);
            return true;
        }
        if (kit_inside(tab_rect(t, i), x, y)) {
            kit_tabs_select(&t->base, i);
            return true;
        }
    }
    return true;
}

static bool tabs_event(KitObject *self, const KitEvent *e)
{
    KitTabs *t = (KitTabs *)self;
    KitObject *visible[1];
    KitRect strip = {self->area.x, self->area.y, self->area.w, STRIP_H};

    if (e->kind == KIT_EV_THEME || e->kind == KIT_EV_TIMER || e->kind == KIT_EV_FOCUS) {
        return kit_broadcast(t->child, t->count, e);
    }
    if (e->kind == KIT_EV_BUTTON && e->pressed && kit_inside(strip, e->x, e->y)) {
        t->strip_down = true;
        kit_damage(self->area);
        return strip_press(t, e->x, e->y);
    }
    if (e->kind == KIT_EV_BUTTON && !e->pressed && t->strip_down) {
        t->strip_down = false;
        kit_damage((KitRect){0, 0, 0, 0});
        return true;
    }
    if (t->selected < 0 || t->selected >= t->count) {
        return false;
    }
    visible[0] = t->child[t->selected];
    return kit_route(&t->pointer, visible, 1, e);
}

static int32_t tabs_get(KitObject *self, uint32_t property, KitValue *out)
{
    if (property != KIT_PROP_SELECTED) {
        return KIT_NO_PROPERTY;
    }
    out->type = KIT_VALUE_INT;
    out->number = ((KitTabs *)self)->selected;
    return 0;
}

static int32_t tabs_set(KitObject *self, uint32_t property, const KitValue *value)
{
    KitTabs *t = (KitTabs *)self;

    if (property == KIT_PROP_FOCUS && t->selected >= 0 && t->selected < t->count) {
        return kit_focus_child(&t->pointer, &t->child[t->selected], 1, value);
    }
    if (property != KIT_PROP_SELECTED) {
        return KIT_NO_PROPERTY;
    }
    kit_tabs_select(self, value->number);
    return 0;
}

const KitClassTable kit_tabs_class = {KIT_OBJECT_V1, "Tabs",       sizeof(KitTabs), 0,        tabs_destroy,
                                      tabs_measure,  tabs_place,   tabs_draw,       tabs_event, tabs_get,
                                      tabs_set};

int32_t kit_tabs_add(KitObject *tabs, const char *label, KitObject *child, bool closable)
{
    KitTabs *t = (KitTabs *)tabs;
    int32_t i;

    if (!tabs || tabs->table != &kit_tabs_class || !child || t->count >= KIT_MAX_CHILDREN) {
        return -1;
    }
    i = t->count++;
    t->child[i] = child;
    t->closable[i] = closable;
    strncpy(t->label[i], label ? label : "", LABEL_MAX - 1);
    t->label[i][LABEL_MAX - 1] = '\0';
    if (i == 0) {
        t->selected = 0;
        place_selected(t);
    }
    return i;
}

void kit_tabs_remove(KitObject *tabs, int32_t index)
{
    KitTabs *t = (KitTabs *)tabs;
    bool was_selected;

    if (!tabs || tabs->table != &kit_tabs_class || index < 0 || index >= t->count) {
        return;
    }
    was_selected = index == t->selected;
    kit_forget(&t->pointer, t->child[index]);
    kit_destroy(t->child[index]);
    for (int32_t i = index; i + 1 < t->count; i++) {
        t->child[i] = t->child[i + 1];
        t->closable[i] = t->closable[i + 1];
        memcpy(t->label[i], t->label[i + 1], LABEL_MAX);
    }
    t->count--;
    t->selected = index < t->selected ? t->selected - 1 : t->selected;
    t->selected = t->selected >= t->count ? t->count - 1 : t->selected;
    if (was_selected && t->count > 0) {
        place_selected(t);
        tell(t, KIT_SELECTED, t->selected);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
