/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#include <string.h>

#define LABEL_MAX 31
#define ITEM_H 24
#define RULE_H 9
#define EDGE 4
#define TEXT_X 36
#define TEXT_END 16
#define KEY_ENTER 40u
#define KEY_ESCAPE 41u
#define KEY_DOWN 81u
#define KEY_UP 82u
#define KEY_PAD_ENTER 88u

typedef struct {
    char label[LABEL_MAX + 1];
    uint32_t icon;
    int32_t command;
    bool disabled;
} Item;

/* The menu's card is part of the area, which is the whole window: the rest of it takes the press that
 * closes the menu. A release chooses only once the pointer has been on an item since the menu opened,
 * so that the release of the press that opened it does nothing. */
typedef struct {
    KitObject base;
    KitWindow *kw;
    Item items[KIT_POPUP_MAX];
    int32_t count, lit;
    int32_t x, y; /* where it was asked for */
    KitRect card;
    bool up, moved;
} KitPopup;

static int32_t item_height(const Item *i)
{
    return i->label[0] ? ITEM_H : RULE_H;
}

static KitRect item_rect(const KitPopup *p, int32_t item)
{
    int32_t y = p->card.y + EDGE;

    if (item < 0) {
        return (KitRect){0, 0, 0, 0};
    }
    for (int32_t i = 0; i < item; i++) {
        y += item_height(&p->items[i]);
    }
    return (KitRect){p->card.x + 2, y, p->card.w - 4, item_height(&p->items[item])};
}

static bool can_choose(const KitPopup *p, int32_t item)
{
    return item >= 0 && p->items[item].label[0] && !p->items[item].disabled;
}

/* The item at x, y that can be chosen, or -1. */
static int32_t item_at(const KitPopup *p, int32_t x, int32_t y)
{
    for (int32_t i = 0; i < p->count; i++) {
        if (can_choose(p, i) && kit_inside(item_rect(p, i), x, y)) {
            return i;
        }
    }
    return -1;
}

static void light(KitPopup *p, int32_t item)
{
    kit_damage(item_rect(p, p->lit));
    p->lit = item;
    kit_damage(item_rect(p, item));
}

static void release(KitPopup *p)
{
    if (p->up) {
        p->up = false;
        kit_window_modal(p->kw, &p->base, NULL);
    }
}

static void popup_destroy(KitObject *self)
{
    release((KitPopup *)self);
}

static void popup_place(KitObject *self, KitRect area)
{
    KitPopup *p = (KitPopup *)self;
    int32_t w = 0;
    int32_t h = 2 * EDGE;

    for (int32_t i = 0; i < p->count; i++) {
        int32_t length = (int32_t)strlen(p->items[i].label);
        w = length > w ? length : w;
        h += item_height(&p->items[i]);
    }
    w = TEXT_X + w * KIT_GLYPH_W + TEXT_END;
    int32_t x = p->x + w > area.w ? area.w - w : p->x;
    int32_t y = p->y + h > area.h ? area.h - h : p->y;
    p->card = (KitRect){x > 0 ? x : 0, y > 0 ? y : 0, w, h};
}

static void popup_draw(KitObject *self, KitCanvas *canvas)
{
    KitPopup *p = (KitPopup *)self;

    kit_fill(canvas, p->card, KIT_ROLE_BAR);
    kit_shape(canvas, KIT_SHAPE_FRAME, p->card, KIT_ROLE_DARK);
    for (int32_t i = 0; i < p->count; i++) {
        const Item *item = &p->items[i];
        KitRect r = item_rect(p, i);
        uint8_t paper = i == p->lit ? KIT_ROLE_SELECT : KIT_ROLE_BAR;
        if (!item->label[0]) {
            kit_fill(canvas, (KitRect){r.x + 4, r.y + RULE_H / 2, r.w - 8, 1}, KIT_ROLE_DARK);
            continue;
        }
        if (i == p->lit) {
            kit_fill(canvas, r, paper);
        }
        if (item->icon != KIT_ICON_NONE) {
            kit_icon(canvas, p->card.x + 10, r.y + (ITEM_H - KIT_ICON_SIZE) / 2, item->icon, item->disabled);
        }
        kit_text_face(canvas, p->card.x + TEXT_X, r.y + (ITEM_H - KIT_GLYPH_H) / 2, item->label,
                      item->disabled ? KIT_ROLE_DARK : KIT_ROLE_INK, paper, true);
    }
}

/* Closes the menu and tells the owner, who may destroy it: the last use of it. */
static bool finish(KitPopup *p, uint32_t what, int32_t command)
{
    release(p);
    kit_notify_as(&p->base, what, command);
    return true;
}

static bool key(KitPopup *p, uint32_t code)
{
    int32_t step = code == KEY_DOWN ? 1 : -1;

    if (code == KEY_ESCAPE) {
        return finish(p, KIT_CLOSED, 0);
    }
    if ((code == KEY_ENTER || code == KEY_PAD_ENTER) && can_choose(p, p->lit)) {
        return finish(p, KIT_ACTIVATED, p->items[p->lit].command);
    }
    if (code == KEY_DOWN || code == KEY_UP) {
        int32_t i = p->lit < 0 && step < 0 ? p->count : p->lit;
        for (int32_t n = 0; n < p->count; n++) {
            i = (i + step + p->count) % p->count;
            if (can_choose(p, i)) {
                light(p, i);
                break;
            }
        }
    }
    return true;
}

static bool popup_event(KitObject *self, const KitEvent *e)
{
    KitPopup *p = (KitPopup *)self;

    if (e->kind == KIT_EV_TIMER || e->kind == KIT_EV_THEME || e->kind == KIT_EV_FOCUS) {
        return false;
    }
    kit_damage((KitRect){0, 0, 0, 0});
    if (e->kind == KIT_EV_KEY && e->pressed) {
        return key(p, e->code);
    }
    if (e->kind == KIT_EV_MOTION) {
        int32_t item = item_at(p, e->x, e->y);
        p->moved = p->moved || item >= 0;
        if (item != p->lit && (item >= 0 || p->moved)) {
            light(p, item);
        }
    } else if (e->kind == KIT_EV_BUTTON) {
        int32_t item = item_at(p, e->x, e->y);
        if (item >= 0 && (e->pressed || p->moved)) {
            return finish(p, KIT_ACTIVATED, p->items[item].command);
        }
        if (e->pressed && !kit_inside(p->card, e->x, e->y)) {
            return finish(p, KIT_CLOSED, 0);
        }
    }
    return true;
}

const KitClassTable kit_popup_class = {KIT_OBJECT_V2, "Popup",    sizeof(KitPopup), 0, popup_destroy, 0,
                                       popup_place,   popup_draw, popup_event,      0, 0,             0};

KitObject *kit_popup_open(KitWindow *kw, const KitPopupItem *items, int32_t count, int32_t x, int32_t y,
                          KitNotify notify, void *owner)
{
    KitPopup *p = kw && count > 0 && count <= KIT_POPUP_MAX ? (KitPopup *)kit_create("Popup", notify, owner, 0) : NULL;

    if (!p) {
        return NULL;
    }
    p->kw = kw;
    p->count = count;
    p->lit = -1;
    p->x = x;
    p->y = y;
    for (int32_t i = 0; i < count; i++) {
        strncpy(p->items[i].label, items[i].label ? items[i].label : "", LABEL_MAX);
        p->items[i].icon = items[i].icon;
        p->items[i].command = items[i].command;
        p->items[i].disabled = items[i].disabled;
    }
    p->up = true;
    kit_window_modal(kw, &p->base, &p->base);
    return &p->base;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
