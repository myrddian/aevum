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

#define TITLE_MAX 64
#define MARGIN 8
#define TITLE_H 22
#define BTN_H 24
#define BTN_W 72
#define BTN_GAP 8
#define EDGE 4
#define KEY_ENTER 40u
#define KEY_ESCAPE 41u
#define CMD_OK 1
#define CMD_CANCEL 2

/* A bevelled panel over the whole window area it is placed in, which only its owner's host sees:
 * the panel is centred in that area. A notification is held until the end of the event that
 * caused it, so that the owner may destroy the dialog from it. */
typedef struct {
    KitObject base;
    KitWindow *kw;
    char title[TITLE_MAX];
    KitObject *content;
    KitObject *ok;
    KitObject *cancel;
    KitRect panel;
    KitPointer pointer;
    uint32_t pending;
    bool up;
} KitDialog;

static int32_t button_width(KitObject *button)
{
    KitSize want;

    kit_measure(button, &want);
    return want.w > BTN_W ? want.w : BTN_W;
}

static void release(KitDialog *d)
{
    if (d->up) {
        d->up = false;
        kit_window_modal(d->kw, &d->base, NULL);
    }
}

static void dialog_destroy(KitObject *self)
{
    KitDialog *d = (KitDialog *)self;

    release(d);
    kit_destroy(d->content);
    kit_destroy(d->ok);
    kit_destroy(d->cancel);
}

static bool ok_enabled(KitDialog *d)
{
    KitValue v;

    return d->ok && kit_get(d->ok, KIT_PROP_ENABLED, &v) == 0 && v.number != 0;
}

/* Enables OK as the content says. */
static void refresh(KitDialog *d)
{
    KitValue v;

    if (d->ok && d->content && kit_get(d->content, KIT_PROP_ENABLED, &v) == 0) {
        v.number = v.number != 0;
        kit_set(d->ok, KIT_PROP_ENABLED, &v);
    }
}

void kit_dialog_accept(KitObject *dialog)
{
    KitDialog *d = (KitDialog *)dialog;

    if (!dialog || dialog->table != &kit_dialog_class) {
        return;
    }
    if (ok_enabled(d)) {
        d->pending = KIT_ACTIVATED;
    }
}

static int32_t clamp_size(int32_t want, int32_t room)
{
    room -= 2 * EDGE;
    room = room > 0 ? room : 0;
    return want > room ? room : want;
}

static void place_buttons(KitDialog *d)
{
    KitRect p = d->panel;
    int32_t y = p.y + p.h - MARGIN - BTN_H;
    int32_t right = p.x + p.w - MARGIN;

    if (d->cancel) {
        int32_t w = button_width(d->cancel);

        kit_place(d->cancel, (KitRect){right - w, y, w, BTN_H});
        right -= w + BTN_GAP;
    }
    if (d->ok) {
        int32_t w = button_width(d->ok);

        kit_place(d->ok, (KitRect){right - w, y, w, BTN_H});
    }
}

static void dialog_place(KitObject *self, KitRect area)
{
    KitDialog *d = (KitDialog *)self;
    KitSize want;
    int32_t buttons = (d->ok ? button_width(d->ok) : 0) + (d->cancel ? button_width(d->cancel) : 0) +
                      (d->ok && d->cancel ? BTN_GAP : 0);
    int32_t w;
    int32_t h;

    kit_measure(d->content, &want);
    w = clamp_size((want.w > buttons ? want.w : buttons) + 2 * MARGIN, area.w);
    h = clamp_size(TITLE_H + want.h + BTN_H + 3 * MARGIN, area.h);
    d->panel = (KitRect){area.x + (area.w - w) / 2, area.y + (area.h - h) / 2, w, h};
    kit_place(d->content, (KitRect){d->panel.x + MARGIN, d->panel.y + TITLE_H + MARGIN, w - 2 * MARGIN,
                                    h - TITLE_H - 3 * MARGIN - BTN_H});
    place_buttons(d);
    refresh(d);
}

static void dialog_draw(KitObject *self, KitCanvas *canvas)
{
    KitDialog *d = (KitDialog *)self;
    KitRect p = d->panel;

    kit_bevel(canvas, p, true);
    kit_fill(canvas, (KitRect){p.x + 2, p.y + 2, p.w - 4, TITLE_H - 2}, KIT_ROLE_BAR);
    kit_text(canvas, p.x + 2 + MARGIN, p.y + 3, d->title, KIT_ROLE_INK, KIT_ROLE_BAR);
    kit_draw_child(d->content, canvas);
    kit_draw_child(d->ok, canvas);
    kit_draw_child(d->cancel, canvas);
}

static void button_pressed(KitObject *button, uint32_t what, int32_t command, void *owner)
{
    KitDialog *d = owner;

    (void)button;
    if (what != KIT_CLICKED) {
        return;
    }
    if (command == CMD_OK) {
        kit_dialog_accept(&d->base);
    } else {
        d->pending = KIT_CLOSED;
    }
}

/* Ends an event: updates OK, then closes and tells the owner if the event asked for it. The owner
 * may destroy the dialog, so this is the last use of it. */
static bool finish(KitDialog *d)
{
    uint32_t what = d->pending;

    refresh(d);
    if (what) {
        d->pending = 0;
        release(d);
        kit_notify(&d->base, what);
    }
    return true;
}

static void route_mouse(KitDialog *d, const KitEvent *e)
{
    KitObject *visible[3];
    int32_t n = 0;

    if (d->content) {
        visible[n++] = d->content;
    }
    if (d->ok) {
        visible[n++] = d->ok;
    }
    if (d->cancel) {
        visible[n++] = d->cancel;
    }
    d->pointer.x = e->x;
    d->pointer.y = e->y;
    kit_route(&d->pointer, visible, n, e);
}

static void press_key(KitDialog *d, const KitEvent *e)
{
    if (e->code == KEY_ESCAPE) {
        d->pending = KIT_CLOSED;
    } else if (!kit_event(d->content, e) && e->code == KEY_ENTER) {
        kit_dialog_accept(&d->base);
    }
}

static bool dialog_event(KitObject *self, const KitEvent *e)
{
    KitDialog *d = (KitDialog *)self;

    switch (e->kind) {
    case KIT_EV_KEY:
        if (e->pressed) {
            press_key(d, e);
        }
        break;
    case KIT_EV_CHAR:
        kit_event(d->content, e);
        break;
    case KIT_EV_MOTION:
    case KIT_EV_BUTTON:
    case KIT_EV_WHEEL:
        route_mouse(d, e);
        break;
    case KIT_EV_TIMER:
        kit_event(d->content, e);
        return false;
    default:
        return false;
    }
    return finish(d);
}

static int32_t dialog_get(KitObject *self, uint32_t property, KitValue *out)
{
    return kit_get(((KitDialog *)self)->content, property, out);
}

static int32_t dialog_set(KitObject *self, uint32_t property, const KitValue *value)
{
    return kit_set(((KitDialog *)self)->content, property, value);
}

const KitClassTable kit_dialog_class = {KIT_OBJECT_V2, "Dialog",    sizeof(KitDialog), 0,
                                        dialog_destroy, 0,          dialog_place,      dialog_draw,
                                        dialog_event,   dialog_get, dialog_set};

static KitObject *make_button(KitDialog *d, const char *text, int32_t command)
{
    KitValue v = {KIT_VALUE_TEXT, 0, text};
    KitObject *b = text ? kit_create("Button", button_pressed, d, command) : NULL;

    kit_set(b, KIT_PROP_TEXT, &v);
    return b;
}

KitObject *kit_dialog_open(KitWindow *kw, const char *title, KitObject *content, const char *ok, const char *cancel)
{
    KitObject *self = kw ? kit_create("Dialog", NULL, NULL, 0) : NULL;
    KitDialog *d = (KitDialog *)self;

    if (!self) {
        kit_destroy(content);
        return NULL;
    }
    strncpy(d->title, title ? title : "", TITLE_MAX - 1);
    d->kw = kw;
    d->content = content;
    d->ok = make_button(d, ok, CMD_OK);
    d->cancel = make_button(d, cancel, CMD_CANCEL);
    d->up = true;
    kit_window_modal(kw, self, self);
    return self;
}

KitRect kit_dialog_panel(KitObject *dialog)
{
    KitRect none = {0, 0, 0, 0};

    if (!dialog || dialog->table != &kit_dialog_class) {
        return none;
    }
    return ((KitDialog *)dialog)->panel;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
