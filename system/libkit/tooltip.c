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

#define TEXT_MAX 64
#define PAD 4

/* A short label in a small box, drawn where its owner places it. Empty text draws nothing. */
typedef struct {
    KitObject base;
    char text[TEXT_MAX];
} KitTooltip;

static void tooltip_measure(KitObject *self, KitSize *wanted)
{
    wanted->w = (int32_t)strlen(((KitTooltip *)self)->text) * KIT_GLYPH_W + 2 * PAD;
    wanted->h = KIT_GLYPH_H + 2;
}

static void tooltip_draw(KitObject *self, KitCanvas *canvas)
{
    KitRect a = self->area;
    KitTooltip *t = (KitTooltip *)self;

    if (!t->text[0]) {
        return;
    }
    kit_bevel(canvas, a, true);
    kit_fill(canvas, (KitRect){a.x + 1, a.y + 1, a.w - 2, a.h - 2}, KIT_ROLE_CHIP);
    kit_text(canvas, a.x + PAD, a.y + 1, t->text, KIT_ROLE_INK, KIT_ROLE_CHIP);
}

static int32_t tooltip_get(KitObject *self, uint32_t property, KitValue *out)
{
    if (property != KIT_PROP_TEXT) {
        return KIT_NO_PROPERTY;
    }
    out->type = KIT_VALUE_TEXT;
    out->text = ((KitTooltip *)self)->text;
    return 0;
}

static int32_t tooltip_set(KitObject *self, uint32_t property, const KitValue *value)
{
    KitTooltip *t = (KitTooltip *)self;

    if (property != KIT_PROP_TEXT) {
        return KIT_NO_PROPERTY;
    }
    strncpy(t->text, value->text ? value->text : "", TEXT_MAX - 1);
    t->text[TEXT_MAX - 1] = '\0';
    return 0;
}

const KitClassTable kit_tooltip_class = {KIT_OBJECT_V2, "Tooltip",    sizeof(KitTooltip), 0,           0,
                                         tooltip_measure, 0,          tooltip_draw,       0,           tooltip_get,
                                         tooltip_set};
