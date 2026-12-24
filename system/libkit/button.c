// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#include <string.h>

#define TEXT_MAX 32
#define PAD 8
#define HEIGHT 24

/* A text button for dialogs. A press inside arms it, and a release inside notifies KIT_CLICKED
 * with its command. Hit tests use the event's own x and y. */
typedef struct {
    KitObject base;
    char text[TEXT_MAX];
    bool enabled;
    bool armed;
    bool inside;
    bool smooth;
} KitButton;

static void button_init(KitObject *self)
{
    ((KitButton *)self)->enabled = true;
}

static void button_measure(KitObject *self, KitSize *wanted)
{
    wanted->w = (int32_t)strlen(((KitButton *)self)->text) * KIT_GLYPH_W + 2 * PAD;
    wanted->h = HEIGHT;
}

static void button_draw(KitObject *self, KitCanvas *canvas)
{
    KitButton *b = (KitButton *)self;
    KitRect a = self->area;
    bool down = b->armed && b->inside;
    int32_t w = (int32_t)strlen(b->text) * KIT_GLYPH_W;

    kit_bevel(canvas, a, !down);
    kit_text_face(canvas, a.x + (a.w - w) / 2 + down, a.y + (a.h - KIT_GLYPH_H) / 2 + down, b->text,
                  b->enabled ? KIT_ROLE_INK : KIT_ROLE_DARK, KIT_ROLE_FACE, b->smooth);
}

static bool button_handle(KitObject *self, const KitEvent *e)
{
    KitButton *b = (KitButton *)self;
    bool inside = kit_inside(self->area, e->x, e->y);

    if (e->kind == KIT_EV_MOTION && b->armed) {
        b->inside = inside;
        return true;
    }
    if (e->kind != KIT_EV_BUTTON || !b->enabled) {
        return false;
    }
    if (e->pressed && inside) {
        b->armed = true;
        b->inside = true;
        return true;
    }
    if (!e->pressed && b->armed) {
        b->armed = false;
        b->inside = false;
        if (inside) {
            kit_notify(self, KIT_CLICKED);
        }
        return true;
    }
    return false;
}

static bool button_event(KitObject *self, const KitEvent *e)
{
    KitRect area = self->area; /* the owner's notify may destroy the object */
    bool consumed = button_handle(self, e);

    if (consumed) {
        kit_damage(area);
    }
    return consumed;
}

static int32_t button_get(KitObject *self, uint32_t property, KitValue *out)
{
    KitButton *b = (KitButton *)self;

    if (property == KIT_PROP_TEXT) {
        out->type = KIT_VALUE_TEXT;
        out->text = b->text;
    } else if (property == KIT_PROP_ENABLED) {
        out->type = KIT_VALUE_INT;
        out->number = b->enabled;
    } else {
        return KIT_NO_PROPERTY;
    }
    return 0;
}

static int32_t button_set(KitObject *self, uint32_t property, const KitValue *value)
{
    KitButton *b = (KitButton *)self;

    if (property == KIT_PROP_TEXT) {
        strncpy(b->text, value->text ? value->text : "", TEXT_MAX - 1);
        b->text[TEXT_MAX - 1] = '\0';
    } else if (property == KIT_PROP_ENABLED) {
        b->enabled = value->number != 0;
        b->armed = b->armed && b->enabled;
    } else if (property == KIT_PROP_SMOOTH) {
        b->smooth = value->number != 0;
    } else {
        return KIT_NO_PROPERTY;
    }
    return 0;
}

const KitClassTable kit_button_class = {KIT_OBJECT_V1, "Button",    sizeof(KitButton), button_init, 0,
                                        button_measure, 0,          button_draw,       button_event, button_get,
                                        button_set};
