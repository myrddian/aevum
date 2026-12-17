/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

bool kit_inside(KitRect area, int32_t x, int32_t y)
{
    return x >= area.x && y >= area.y && x < area.x + area.w && y < area.y + area.h;
}

void kit_draw_child(KitObject *child, KitCanvas *canvas)
{
    if (!child) {
        return;
    }
    KitRect saved = canvas->clip;
    int32_t x0 = child->area.x > saved.x ? child->area.x : saved.x;
    int32_t y0 = child->area.y > saved.y ? child->area.y : saved.y;
    int32_t x1 = child->area.x + child->area.w;
    int32_t y1 = child->area.y + child->area.h;
    x1 = x1 < saved.x + saved.w ? x1 : saved.x + saved.w;
    y1 = y1 < saved.y + saved.h ? y1 : saved.y + saved.h;

    if (x1 > x0 && y1 > y0) {
        canvas->clip = (KitRect){x0, y0, x1 - x0, y1 - y0};
        kit_draw(child, canvas);
        canvas->clip = saved;
    }
}

static KitObject *child_at(KitObject *const *visible, int32_t count, int32_t x, int32_t y)
{
    for (int32_t i = 0; i < count; i++) {
        if (visible[i] && kit_inside(visible[i]->area, x, y)) {
            return visible[i];
        }
    }
    return NULL;
}

static KitObject *focused(const KitPointer *p, KitObject *const *visible, int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        if (visible[i] == p->focus) {
            return p->focus;
        }
    }
    return count > 0 ? visible[0] : NULL;
}

/* Hit tests use the event's own position: a tracked one goes stale when a relayout moves a child
 * under a pointer that has not moved since. */
static bool route_button(KitPointer *p, KitObject *const *visible, int32_t count, const KitEvent *e)
{
    KitObject *target;

    p->x = e->x;
    p->y = e->y;
    if (e->pressed) {
        target = child_at(visible, count, e->x, e->y);
        p->grab = target;
        if (target) {
            p->focus = target;
        }
    } else {
        target = p->grab ? p->grab : child_at(visible, count, e->x, e->y);
        p->grab = NULL;
    }
    return target && kit_event(target, e);
}

/* The child that the pointer left gets the motion too, outside its area, to drop its hover. The
 * motion counts as consumed when either child consumed it, so that the host redraws. */
static bool route_motion(KitPointer *p, KitObject *const *visible, int32_t count, const KitEvent *e)
{
    KitObject *target;
    bool left = false;

    p->x = e->x;
    p->y = e->y;
    target = p->grab ? p->grab : child_at(visible, count, e->x, e->y);
    if (p->hover && p->hover != target) {
        left = kit_event(p->hover, e);
    }
    p->hover = target;
    return (target && kit_event(target, e)) || left;
}

bool kit_route(KitPointer *p, KitObject *const *visible, int32_t count, const KitEvent *e)
{
    KitObject *target;

    switch (e->kind) {
    case KIT_EV_MOTION:
        return route_motion(p, visible, count, e);
    case KIT_EV_WHEEL:
        target = child_at(visible, count, e->x, e->y);
        return target && kit_event(target, e);
    case KIT_EV_BUTTON:
        return route_button(p, visible, count, e);
    case KIT_EV_KEY:
    case KIT_EV_CHAR:
    case KIT_EV_MENU:
        target = focused(p, visible, count);
        return target && kit_event(target, e);
    default:
        return false;
    }
}

bool kit_broadcast(KitObject *const *children, int32_t count, const KitEvent *e)
{
    bool consumed = false;

    for (int32_t i = 0; i < count; i++) {
        consumed = kit_event(children[i], e) || consumed;
    }
    return consumed;
}

int32_t kit_focus_child(KitPointer *p, KitObject *const *children, int32_t count, const KitValue *value)
{
    for (int32_t i = 0; i < count; i++) {
        KitObject *child = children[i];
        if (child && (child == value->object || kit_set(child, KIT_PROP_FOCUS, value) == 0)) {
            p->focus = child;
            return 0;
        }
    }
    return KIT_NO_PROPERTY;
}

void kit_forget(KitPointer *p, const KitObject *child)
{
    if (p->grab == child) {
        p->grab = NULL;
    }
    if (p->focus == child) {
        p->focus = NULL;
    }
    if (p->hover == child) {
        p->hover = NULL;
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
