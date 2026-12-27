/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

typedef struct {
    KitObject base;
    KitPointer pointer;
    int32_t count;
    bool vertical;
    KitObject *child[KIT_MAX_CHILDREN];
    int32_t fixed[KIT_MAX_CHILDREN];
} KitStack;

static void stack_destroy(KitObject *self)
{
    KitStack *s = (KitStack *)self;

    for (int32_t i = 0; i < s->count; i++) {
        kit_destroy(s->child[i]);
    }
}

static void stack_measure(KitObject *self, KitSize *wanted)
{
    KitStack *s = (KitStack *)self;
    int32_t along = 0;
    int32_t across = 0;

    for (int32_t i = 0; i < s->count; i++) {
        KitSize w;
        kit_measure(s->child[i], &w);
        int32_t a = s->vertical ? w.h : w.w;
        int32_t c = s->vertical ? w.w : w.h;
        along += s->fixed[i] > 0 ? s->fixed[i] : a;
        across = c > across ? c : across;
    }
    wanted->w = s->vertical ? across : along;
    wanted->h = s->vertical ? along : across;
}

/* Fixed children take their pixels; the flexible ones share the rest, the last taking what the
 * division leaves. */
static void stack_place(KitObject *self, KitRect area)
{
    KitStack *s = (KitStack *)self;
    int32_t total = s->vertical ? area.h : area.w;
    int32_t flexible = 0;
    int32_t left = total;
    int32_t at = s->vertical ? area.y : area.x;

    for (int32_t i = 0; i < s->count; i++) {
        flexible += s->fixed[i] == 0;
        left -= s->fixed[i];
    }
    left = left < 0 ? 0 : left;
    for (int32_t i = 0; i < s->count; i++) {
        int32_t size = s->fixed[i];
        if (size == 0) {
            size = flexible == 1 ? left : left / flexible;
            left -= size;
            flexible--;
        }
        KitRect r = s->vertical ? (KitRect){area.x, at, area.w, size} : (KitRect){at, area.y, size, area.h};
        kit_place(s->child[i], r);
        at += size;
    }
}

static void stack_draw(KitObject *self, KitCanvas *canvas)
{
    KitStack *s = (KitStack *)self;

    for (int32_t i = 0; i < s->count; i++) {
        kit_draw_child(s->child[i], canvas);
    }
}

static bool stack_event(KitObject *self, const KitEvent *e)
{
    KitStack *s = (KitStack *)self;

    if (e->kind == KIT_EV_THEME || e->kind == KIT_EV_TIMER || e->kind == KIT_EV_FOCUS) {
        return kit_broadcast(s->child, s->count, e);
    }
    return kit_route(&s->pointer, s->child, s->count, e);
}

static int32_t stack_get(KitObject *self, uint32_t property, KitValue *out)
{
    if (property != KIT_PROP_VERTICAL) {
        return KIT_NO_PROPERTY;
    }
    out->type = KIT_VALUE_INT;
    out->number = ((KitStack *)self)->vertical;
    return 0;
}

static int32_t stack_set(KitObject *self, uint32_t property, const KitValue *value)
{
    KitStack *s = (KitStack *)self;

    if (property == KIT_PROP_FOCUS) {
        return kit_focus_child(&s->pointer, s->child, s->count, value);
    }
    if (property != KIT_PROP_VERTICAL) {
        return KIT_NO_PROPERTY;
    }
    ((KitStack *)self)->vertical = value->number != 0;
    kit_place(self, self->area);
    return 0;
}

const KitClassTable kit_stack_class = {KIT_OBJECT_V2, "Stack",      sizeof(KitStack), 0,         stack_destroy,
                                       stack_measure, stack_place,  stack_draw,       stack_event, stack_get,
                                       stack_set};

void kit_stack_add(KitObject *stack, KitObject *child, int32_t fixed)
{
    KitStack *s = (KitStack *)stack;

    if (!stack || stack->table != &kit_stack_class || !child || s->count >= KIT_MAX_CHILDREN) {
        return;
    }
    s->child[s->count] = child;
    s->fixed[s->count] = fixed > 0 ? fixed : 0;
    s->count++;
    kit_place(stack, stack->area);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
