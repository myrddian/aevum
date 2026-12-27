// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#define THICK 16 /* the bar's width, and the size of each arrow cell: one icon */
#define MIN_THUMB 8
#define WHEEL_LINES 3

/* A scroll bar, vertical unless KIT_PROP_VERTICAL says 0. range packs total << 16 | visible and
 * value is the first visible line. Arrow cells hold atlas icons. A press on the track pages by
 * visible lines, a press on the thumb drags it, a wheel event scrolls by its code in notches of 3
 * lines (a positive count scrolls up, a negative one, as an unsigned word, down). A change that
 * the pointer made notifies KIT_CHANGED; one that the owner set does not. */
typedef struct {
    KitObject base;
    int32_t total, visible, value;
    bool horizontal;
    int32_t grab; /* pixels from the thumb's start to the pointer while dragging, else -1 */
    int32_t held; /* 0 none, 1 first arrow, 2 second arrow */
} KitScroll;

static void scroll_init(KitObject *self)
{
    KitScroll *s = (KitScroll *)self;

    s->grab = -1;
    s->total = 1;
    s->visible = 1;
}

static int32_t along(const KitScroll *s, int32_t x, int32_t y)
{
    return s->horizontal ? x - s->base.area.x : y - s->base.area.y;
}

static int32_t length(const KitScroll *s)
{
    return s->horizontal ? s->base.area.w : s->base.area.h;
}

static int32_t max_value(const KitScroll *s)
{
    return s->total > s->visible ? s->total - s->visible : 0;
}

/* The track runs between the two arrow cells. */
static int32_t track_length(const KitScroll *s)
{
    int32_t t = length(s) - 2 * THICK;
    return t > 0 ? t : 0;
}

static int32_t thumb_length(const KitScroll *s)
{
    int32_t track = track_length(s);
    int32_t t = s->total > 0 ? track * s->visible / s->total : track;

    t = t < MIN_THUMB ? MIN_THUMB : t;
    return t > track ? track : t;
}

/* Offset of the thumb's start from the start of the track. */
static int32_t thumb_offset(const KitScroll *s)
{
    int32_t room = track_length(s) - thumb_length(s);
    int32_t m = max_value(s);

    return m > 0 ? room * s->value / m : 0;
}

static KitRect cell(const KitScroll *s, int32_t start, int32_t size)
{
    KitRect a = s->base.area;

    return s->horizontal ? (KitRect){a.x + start, a.y, size, a.h} : (KitRect){a.x, a.y + start, a.w, size};
}

static void draw_arrow(const KitScroll *s, KitCanvas *canvas, int32_t which)
{
    static const uint32_t vertical_icon[2] = {KIT_ICON_ARROW_UP, KIT_ICON_ARROW_DOWN};
    static const uint32_t horizontal_icon[2] = {KIT_ICON_ARROW_LEFT, KIT_ICON_ARROW_RIGHT};
    KitRect r = cell(s, which ? length(s) - THICK : 0, THICK);

    kit_bevel(canvas, r, s->held != which + 1);
    kit_icon(canvas, r.x, r.y, s->horizontal ? horizontal_icon[which] : vertical_icon[which], false);
}

static void scroll_draw(KitObject *self, KitCanvas *canvas)
{
    KitScroll *s = (KitScroll *)self;

    kit_fill(canvas, self->area, KIT_ROLE_DARK);
    kit_fill(canvas, cell(s, THICK, track_length(s)), KIT_ROLE_BAR);
    if (track_length(s) > 0 && max_value(s) > 0) {
        kit_bevel(canvas, cell(s, THICK + thumb_offset(s), thumb_length(s)), true);
    }
    draw_arrow(s, canvas, 0);
    draw_arrow(s, canvas, 1);
}

static void scroll_measure(KitObject *self, KitSize *wanted)
{
    wanted->w = THICK;
    wanted->h = 3 * THICK;
    if (((KitScroll *)self)->horizontal) {
        wanted->w = 3 * THICK;
        wanted->h = THICK;
    }
}

static void move_to(KitScroll *s, int32_t value)
{
    value = value < 0 ? 0 : value;
    value = value > max_value(s) ? max_value(s) : value;
    if (value != s->value) {
        s->value = value;
        kit_notify(&s->base, KIT_CHANGED);
    }
}

/* The thumb start under the pointer sets the value in proportion. */
static void drag_to(KitScroll *s, int32_t pointer)
{
    int32_t room = track_length(s) - thumb_length(s);
    int32_t start = pointer - s->grab - THICK;

    start = start < 0 ? 0 : start;
    start = start > room ? room : start;
    move_to(s, room > 0 ? (start * max_value(s) + room / 2) / room : 0);
}

static bool scroll_press(KitScroll *s, int32_t at)
{
    int32_t start = THICK + thumb_offset(s);

    s->held = 0;
    if (at < THICK) {
        s->held = 1;
        move_to(s, s->value - 1);
    } else if (at >= length(s) - THICK) {
        s->held = 2;
        move_to(s, s->value + 1);
    } else if (at >= start && at < start + thumb_length(s)) {
        s->grab = at - start;
    } else {
        move_to(s, s->value + (at < start ? -s->visible : s->visible));
    }
    return true;
}

static bool scroll_handle(KitObject *self, const KitEvent *e)
{
    KitScroll *s = (KitScroll *)self;

    if (e->kind == KIT_EV_WHEEL && kit_inside(self->area, e->x, e->y)) {
        move_to(s, s->value - (int32_t)e->code * WHEEL_LINES);
        return true;
    }
    if (e->kind == KIT_EV_MOTION && s->grab >= 0) {
        drag_to(s, along(s, e->x, e->y));
        return true;
    }
    if (e->kind == KIT_EV_BUTTON && e->pressed && kit_inside(self->area, e->x, e->y)) {
        return scroll_press(s, along(s, e->x, e->y));
    }
    if (e->kind == KIT_EV_BUTTON && !e->pressed && (s->grab >= 0 || s->held)) {
        s->grab = -1;
        s->held = 0;
        return true;
    }
    return false;
}

/* What the bar consumes redraws the bar; its owner, told of a new value, marks what that changes. */
static bool scroll_event(KitObject *self, const KitEvent *e)
{
    KitRect area = self->area; /* the owner's notify may destroy the object */
    bool consumed = scroll_handle(self, e);

    if (consumed) {
        kit_damage(area);
    }
    return consumed;
}

static int32_t scroll_get(KitObject *self, uint32_t property, KitValue *out)
{
    KitScroll *s = (KitScroll *)self;

    out->type = KIT_VALUE_INT;
    switch (property) {
    case KIT_PROP_VALUE:
        out->number = s->value;
        return 0;
    case KIT_PROP_RANGE:
        out->number = (int32_t)((uint32_t)s->total << 16 | (uint32_t)s->visible);
        return 0;
    case KIT_PROP_VERTICAL:
        out->number = !s->horizontal;
        return 0;
    default:
        return KIT_NO_PROPERTY;
    }
}

static int32_t scroll_set(KitObject *self, uint32_t property, const KitValue *value)
{
    KitScroll *s = (KitScroll *)self;

    switch (property) {
    case KIT_PROP_VALUE:
        s->value = value->number < 0 ? 0 : value->number;
        break;
    case KIT_PROP_RANGE:
        s->total = (value->number >> 16) & 0xFFFF;
        s->visible = value->number & 0xFFFF;
        break;
    case KIT_PROP_VERTICAL:
        s->horizontal = value->number == 0;
        return 0;
    default:
        return KIT_NO_PROPERTY;
    }
    s->value = s->value > max_value(s) ? max_value(s) : s->value;
    return 0;
}

const KitClassTable kit_scrollbar_class = {KIT_OBJECT_V2, "ScrollBar",    sizeof(KitScroll), scroll_init, 0,
                                           scroll_measure, 0,             scroll_draw,       scroll_event, scroll_get,
                                           scroll_set};
