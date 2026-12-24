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

#define TEXT_MAX 127
#define PAD 2
#define KEY_BACKSPACE 42u
#define KEY_ENTER 40u
#define KEY_END 77u
#define KEY_HOME 74u
#define KEY_DELETE 76u
#define KEY_RIGHT 79u
#define KEY_LEFT 80u

/* One line of editable text on the pane colour, up to 127 bytes. The caret is a one pixel line in
 * the accent role. Text wider than the field scrolls to keep the caret on the field. Edits notify
 * KIT_CHANGED and Enter KIT_ACTIVATED. Setting the text puts the caret at its end and does not
 * notify. */
typedef struct {
    KitObject base;
    char text[TEXT_MAX + 1];
    int32_t length, caret, first;
    bool smooth;
} KitField;

static int32_t columns(const KitField *f)
{
    int32_t n = (f->base.area.w - 2 * PAD) / KIT_GLYPH_W;
    return n > 1 ? n : 1;
}

/* The caret stays within the columns the field has, the last of which is its own. */
static void reveal(KitField *f)
{
    if (f->caret < f->first) {
        f->first = f->caret;
    }
    if (f->caret - f->first > columns(f) - 1) {
        f->first = f->caret - (columns(f) - 1);
    }
    /* Never scrolled further than the end of the text needs, so a field set before it was placed
     * shows its text once it has its width. */
    int32_t most = f->length + 1 > columns(f) ? f->length + 1 - columns(f) : 0;

    f->first = f->first > most ? most : f->first;
}

static void field_place(KitObject *self, KitRect area)
{
    (void)area;
    reveal((KitField *)self);
}

static void field_measure(KitObject *self, KitSize *wanted)
{
    (void)self;
    wanted->w = 10 * KIT_GLYPH_W + 2 * PAD;
    wanted->h = KIT_GLYPH_H + 2 * PAD;
}

static void field_draw(KitObject *self, KitCanvas *canvas)
{
    KitField *f = (KitField *)self;
    KitRect a = self->area;
    KitRect inner = {a.x + PAD, a.y + PAD, a.w - 2 * PAD, a.h - 2 * PAD};
    KitRect saved;

    kit_bevel(canvas, a, false);
    saved = kit_clip_enter(canvas, inner);
    kit_fill(canvas, inner, KIT_ROLE_PANE);
    kit_text_face(canvas, inner.x, inner.y, f->text + f->first, KIT_ROLE_PANE_INK, KIT_ROLE_PANE, f->smooth);
    kit_fill(canvas, (KitRect){inner.x + (f->caret - f->first) * KIT_GLYPH_W, inner.y, 1, KIT_GLYPH_H},
             KIT_ROLE_ACCENT);
    canvas->clip = saved;
}

static void insert(KitField *f, char c)
{
    if (f->length >= TEXT_MAX) {
        return;
    }
    memmove(f->text + f->caret + 1, f->text + f->caret, (size_t)(f->length - f->caret + 1));
    f->text[f->caret++] = c;
    f->length++;
    kit_notify(&f->base, KIT_CHANGED);
}

static void erase(KitField *f, int32_t at)
{
    if (at < 0 || at >= f->length) {
        return;
    }
    memmove(f->text + at, f->text + at + 1, (size_t)(f->length - at));
    f->length--;
    f->caret = at;
    kit_notify(&f->base, KIT_CHANGED);
}

static bool key(KitField *f, uint32_t code)
{
    switch (code) {
    case KEY_LEFT:
        f->caret = f->caret > 0 ? f->caret - 1 : 0;
        break;
    case KEY_RIGHT:
        f->caret = f->caret < f->length ? f->caret + 1 : f->length;
        break;
    case KEY_HOME:
        f->caret = 0;
        break;
    case KEY_END:
        f->caret = f->length;
        break;
    case KEY_BACKSPACE:
        erase(f, f->caret - 1);
        break;
    case KEY_DELETE:
        erase(f, f->caret);
        break;
    case KEY_ENTER:
        kit_notify(&f->base, KIT_ACTIVATED);
        return true;
    default:
        return false;
    }
    reveal(f);
    return true;
}

static bool field_event(KitObject *self, const KitEvent *e)
{
    KitField *f = (KitField *)self;

    if (e->kind == KIT_EV_CHAR && e->code >= 32 && e->code < 256 && e->code != 127) {
        insert(f, (char)e->code);
        reveal(f);
        return true;
    }
    if (e->kind == KIT_EV_KEY && e->pressed) {
        return key(f, e->code);
    }
    if (e->kind == KIT_EV_BUTTON && e->pressed && kit_inside(self->area, e->x, e->y)) {
        int32_t at = f->first + (e->x - self->area.x - PAD + KIT_GLYPH_W / 2) / KIT_GLYPH_W;

        f->caret = at < 0 ? 0 : (at > f->length ? f->length : at);
        reveal(f);
        return true;
    }
    return false;
}

static int32_t field_get(KitObject *self, uint32_t property, KitValue *out)
{
    if (property != KIT_PROP_TEXT) {
        return KIT_NO_PROPERTY;
    }
    out->type = KIT_VALUE_TEXT;
    out->text = ((KitField *)self)->text;
    return 0;
}

static int32_t field_set(KitObject *self, uint32_t property, const KitValue *value)
{
    KitField *f = (KitField *)self;

    if (property == KIT_PROP_SMOOTH) {
        f->smooth = value->number != 0;
        return 0;
    }
    if (property != KIT_PROP_TEXT) {
        return KIT_NO_PROPERTY;
    }
    strncpy(f->text, value->text ? value->text : "", TEXT_MAX);
    f->text[TEXT_MAX] = '\0';
    f->length = (int32_t)strlen(f->text);
    f->caret = f->length;
    f->first = 0;
    reveal(f);
    return 0;
}

const KitClassTable kit_textfield_class = {KIT_OBJECT_V1, "TextField", sizeof(KitField), 0,           0,
                                           field_measure, field_place, field_draw,       field_event, field_get,
                                           field_set};
