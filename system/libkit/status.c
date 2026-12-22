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

#define LEFT_MAX 96
#define FIELD_MAX 24
#define FIELDS 3
#define HEIGHT 20
#define PAD 4

/* A bar of text in the status roles: a left part, and up to three fields packed against the
 * right edge, the last field outermost. */
typedef struct {
    KitObject base;
    char left[LEFT_MAX];
    char field[FIELDS][FIELD_MAX];
} KitStatus;

static void status_measure(KitObject *self, KitSize *wanted)
{
    (void)self;
    wanted->w = 0;
    wanted->h = HEIGHT;
}

static void status_draw(KitObject *self, KitCanvas *canvas)
{
    KitStatus *s = (KitStatus *)self;
    KitRect a = self->area;
    int32_t y = a.y + (a.h - KIT_GLYPH_H) / 2;
    int32_t right = a.x + a.w;

    kit_fill(canvas, a, KIT_ROLE_STATUS);
    kit_text(canvas, a.x + PAD, y, s->left, KIT_ROLE_STATUS_INK, KIT_ROLE_STATUS);
    for (int32_t i = FIELDS - 1; i >= 0; i--) {
        int32_t w = (int32_t)strlen(s->field[i]) * KIT_GLYPH_W;
        if (w > 0) {
            right -= w + 2 * PAD;
            kit_text(canvas, right + PAD, y, s->field[i], KIT_ROLE_STATUS_INK, KIT_ROLE_STATUS);
        }
    }
}

static void copy(char *to, size_t max, const char *from)
{
    strncpy(to, from ? from : "", max - 1);
    to[max - 1] = '\0';
}

static int32_t status_get(KitObject *self, uint32_t property, KitValue *out)
{
    if (property != KIT_PROP_TEXT) {
        return KIT_NO_PROPERTY;
    }
    out->type = KIT_VALUE_TEXT;
    out->text = ((KitStatus *)self)->left;
    return 0;
}

static int32_t status_set(KitObject *self, uint32_t property, const KitValue *value)
{
    if (property != KIT_PROP_TEXT) {
        return KIT_NO_PROPERTY;
    }
    copy(((KitStatus *)self)->left, LEFT_MAX, value->text);
    return 0;
}

const KitClassTable kit_status_class = {KIT_OBJECT_V2, "StatusLine", sizeof(KitStatus), 0,          0,
                                        status_measure, 0,           status_draw,       0,          status_get,
                                        status_set};

void kit_status_text(KitObject *status, const char *left)
{
    if (status && status->table == &kit_status_class) {
        copy(((KitStatus *)status)->left, LEFT_MAX, left);
    }
}

void kit_status_field(KitObject *status, int32_t i, const char *text)
{
    if (status && status->table == &kit_status_class && i >= 0 && i < FIELDS) {
        copy(((KitStatus *)status)->field[i], FIELD_MAX, text);
    }
}
