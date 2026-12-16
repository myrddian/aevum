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

#define TEXT_MAX 96

/* Static text on the face of its owner. */
typedef struct {
    KitObject base;
    char text[TEXT_MAX];
} KitLabel;

static void label_measure(KitObject *self, KitSize *wanted)
{
    wanted->w = (int32_t)strlen(((KitLabel *)self)->text) * KIT_GLYPH_W;
    wanted->h = KIT_GLYPH_H;
}

static void label_draw(KitObject *self, KitCanvas *canvas)
{
    KitRect a = self->area;

    kit_fill(canvas, a, KIT_ROLE_FACE);
    kit_text(canvas, a.x, a.y + (a.h - KIT_GLYPH_H) / 2, ((KitLabel *)self)->text, KIT_ROLE_INK, KIT_ROLE_FACE);
}

static int32_t label_get(KitObject *self, uint32_t property, KitValue *out)
{
    if (property != KIT_PROP_TEXT) {
        return KIT_NO_PROPERTY;
    }
    out->type = KIT_VALUE_TEXT;
    out->text = ((KitLabel *)self)->text;
    return 0;
}

static int32_t label_set(KitObject *self, uint32_t property, const KitValue *value)
{
    KitLabel *l = (KitLabel *)self;

    if (property != KIT_PROP_TEXT) {
        return KIT_NO_PROPERTY;
    }
    strncpy(l->text, value->text ? value->text : "", TEXT_MAX - 1);
    l->text[TEXT_MAX - 1] = '\0';
    return 0;
}

const KitClassTable kit_label_class = {KIT_OBJECT_V1, "Label",    sizeof(KitLabel), 0,         0,
                                       label_measure, 0,          label_draw,       0,         label_get,
                                       label_set};
