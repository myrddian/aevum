/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#define DIVIDER 4
#define SIDE_MIN 48

typedef struct {
    KitObject base;
    KitPointer pointer;
    KitObject *a;
    KitObject *b;
    bool vertical;
    int32_t permille;
    bool dragging;
    int32_t grip; /* pointer offset into the divider where a drag began */
} KitSplit;

static void split_destroy(KitObject *self)
{
    KitSplit *s = (KitSplit *)self;

    kit_destroy(s->a);
    kit_destroy(s->b);
}

static int32_t extent(const KitSplit *s)
{
    return s->vertical ? s->base.area.h : s->base.area.w;
}

/* The first side's size: its share of what the divider leaves, held between the two minimums. */
static int32_t first_size(const KitSplit *s)
{
    int32_t room = extent(s) - DIVIDER;
    int32_t first = room * s->permille / 1000;

    first = first > room - SIDE_MIN ? room - SIDE_MIN : first;
    first = first < SIDE_MIN ? SIDE_MIN : first;
    return first > room ? room / 2 : first;
}

static KitRect divider_rect(const KitSplit *s)
{
    KitRect r = s->base.area;
    int32_t first = first_size(s);

    if (s->vertical) {
        return (KitRect){r.x, r.y + first, r.w, DIVIDER};
    }
    return (KitRect){r.x + first, r.y, DIVIDER, r.h};
}

static void split_place(KitObject *self, KitRect area)
{
    KitSplit *s = (KitSplit *)self;
    int32_t first = first_size(s);
    int32_t rest = (s->vertical ? area.h : area.w) - first - DIVIDER;

    rest = rest < 0 ? 0 : rest;
    if (s->vertical) {
        kit_place(s->a, (KitRect){area.x, area.y, area.w, first});
        kit_place(s->b, (KitRect){area.x, area.y + first + DIVIDER, area.w, rest});
    } else {
        kit_place(s->a, (KitRect){area.x, area.y, first, area.h});
        kit_place(s->b, (KitRect){area.x + first + DIVIDER, area.y, rest, area.h});
    }
}

static void split_measure(KitObject *self, KitSize *wanted)
{
    KitSplit *s = (KitSplit *)self;
    KitSize a;
    KitSize b;

    kit_measure(s->a, &a);
    kit_measure(s->b, &b);
    if (s->vertical) {
        wanted->w = a.w > b.w ? a.w : b.w;
        wanted->h = a.h + b.h + DIVIDER;
    } else {
        wanted->w = a.w + b.w + DIVIDER;
        wanted->h = a.h > b.h ? a.h : b.h;
    }
}

static void split_draw(KitObject *self, KitCanvas *canvas)
{
    KitSplit *s = (KitSplit *)self;

    kit_draw_child(s->a, canvas);
    kit_draw_child(s->b, canvas);
    kit_bevel(canvas, divider_rect(s), true);
}

/* A drag moves the divider with the pointer, keeping the offset at which it was taken hold of. */
static void drag_to(KitSplit *s, int32_t x, int32_t y)
{
    int32_t room = extent(s) - DIVIDER;
    int32_t at = s->vertical ? y - s->base.area.y : x - s->base.area.x;
    int32_t first = at - s->grip;

    first = first > room - SIDE_MIN ? room - SIDE_MIN : first;
    first = first < SIDE_MIN ? SIDE_MIN : first;
    s->permille = room > 0 ? (first * 1000 + room - 1) / room : 500;
    kit_place(&s->base, s->base.area);
}

/* A drag lays out and redraws the split's area alone. */
static bool drag_event(KitSplit *s, const KitEvent *e)
{
    if (e->kind == KIT_EV_MOTION) {
        drag_to(s, e->x, e->y);
    } else if (e->kind == KIT_EV_BUTTON && !e->pressed) {
        s->dragging = false;
    }
    kit_damage(s->base.area);
    return true;
}

static bool split_event(KitObject *self, const KitEvent *e)
{
    KitSplit *s = (KitSplit *)self;
    KitObject *both[2];

    if (s->dragging && (e->kind == KIT_EV_MOTION || e->kind == KIT_EV_BUTTON)) {
        return drag_event(s, e);
    }
    both[0] = s->a;
    both[1] = s->b;
    if (e->kind == KIT_EV_BUTTON && e->pressed && kit_inside(divider_rect(s), e->x, e->y)) {
        KitRect d = divider_rect(s);
        s->dragging = true;
        s->grip = s->vertical ? e->y - d.y : e->x - d.x;
        kit_damage((KitRect){0, 0, 0, 0});
        return true;
    }
    if (e->kind == KIT_EV_THEME || e->kind == KIT_EV_TIMER || e->kind == KIT_EV_FOCUS) {
        return kit_broadcast(both, 2, e);
    }
    return kit_route(&s->pointer, both, 2, e);
}

static int32_t split_get(KitObject *self, uint32_t property, KitValue *out)
{
    if (property != KIT_PROP_VERTICAL) {
        return KIT_NO_PROPERTY;
    }
    out->type = KIT_VALUE_INT;
    out->number = ((KitSplit *)self)->vertical;
    return 0;
}

static int32_t split_set(KitObject *self, uint32_t property, const KitValue *value)
{
    KitSplit *s = (KitSplit *)self;
    KitObject *both[2];

    both[0] = s->a;
    both[1] = s->b;
    if (property == KIT_PROP_FOCUS) {
        return kit_focus_child(&s->pointer, both, 2, value);
    }
    if (property != KIT_PROP_VERTICAL) {
        return KIT_NO_PROPERTY;
    }
    ((KitSplit *)self)->vertical = value->number != 0;
    kit_place(self, self->area);
    return 0;
}

const KitClassTable kit_split_class = {KIT_OBJECT_V1, "Split",      sizeof(KitSplit), 0,         split_destroy,
                                       split_measure, split_place,  split_draw,       split_event, split_get,
                                       split_set};

void kit_split_set(KitObject *split, KitObject *a, KitObject *b, bool vertical, int32_t permille)
{
    KitSplit *s = (KitSplit *)split;

    if (!split || split->table != &kit_split_class) {
        return;
    }
    if (s->a != a) {
        kit_forget(&s->pointer, s->a);
        kit_destroy(s->a);
    }
    if (s->b != b) {
        kit_forget(&s->pointer, s->b);
        kit_destroy(s->b);
    }
    s->a = a;
    s->b = b;
    s->vertical = vertical;
    s->permille = permille < 0 ? 0 : permille > 1000 ? 1000 : permille;
    s->pointer.grab = NULL;
    s->pointer.focus = NULL;
    kit_place(split, split->area);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
