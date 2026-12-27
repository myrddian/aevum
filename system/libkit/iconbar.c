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

#define MAX_ITEMS 24
#define TIP_MAX 32
#define BUTTON_W 24
#define BUTTON_H 22
#define SEPARATOR_W 8
#define MARGIN 2
#define BAR_H (BUTTON_H + 2 * MARGIN)
#define SHOW_TICKS 2 /* KIT_EV_TIMER ticks of 250 ms: the tooltip shows after 500 ms */
#define TIP_DX 12
#define TIP_DY 20
#define NONE (-1)

typedef struct {
    uint32_t icon;
    int32_t command;
    bool enabled;
    bool separator;
    char tip[TIP_MAX];
} Item;

/* A toolbar of icon buttons. It owns a Tooltip, placed at the pointer when it shows, limited only by
 * the image, and left there until it hides, so that drawing the bar again never moves it. Each event
 * marks what it changed (kit_damage): the bar, and the tooltip's place as it shows or hides.
 * On a window's canvas the tooltip goes on the window's overlay, which is drawn after everything
 * else; window remembers that window so that the bar can take it off again when destroyed. With no
 * window the bar draws it in its own draw pass. */
typedef struct {
    KitObject base;
    KitObject *tooltip;
    KitWindow *window;
    int32_t count;
    int32_t hover;
    int32_t pressed;
    int32_t ticks;
    bool shown;
    bool placed; /* the tooltip has its place for this showing */
    int32_t px, py;
    Item item[MAX_ITEMS];
} KitIconBar;

static void bar_init(KitObject *self)
{
    KitIconBar *b = (KitIconBar *)self;

    b->hover = NONE;
    b->pressed = NONE;
    b->tooltip = kit_create("Tooltip", 0, 0, 0);
}

static void bar_destroy(KitObject *self)
{
    KitIconBar *b = (KitIconBar *)self;

    kit_window_overlay(b->window, self, NULL);
    kit_destroy(b->tooltip);
}

static int32_t item_x(const KitIconBar *b, int32_t index)
{
    int32_t x = b->base.area.x + MARGIN;

    for (int32_t i = 0; i < index; i++) {
        x += b->item[i].separator ? SEPARATOR_W : BUTTON_W;
    }
    return x;
}

static KitRect item_rect(const KitIconBar *b, int32_t index)
{
    return (KitRect){item_x(b, index), b->base.area.y + MARGIN, BUTTON_W, BUTTON_H};
}

/* The button under a point, or NONE. */
static int32_t item_at(const KitIconBar *b, int32_t x, int32_t y)
{
    for (int32_t i = 0; i < b->count; i++) {
        if (!b->item[i].separator && kit_inside(item_rect(b, i), x, y)) {
            return i;
        }
    }
    return NONE;
}

static void bar_measure(KitObject *self, KitSize *wanted)
{
    KitIconBar *b = (KitIconBar *)self;

    wanted->w = item_x(b, b->count) - self->area.x + MARGIN;
    wanted->h = BAR_H;
}

static void draw_item(const KitIconBar *b, KitCanvas *canvas, int32_t i)
{
    const Item *it = &b->item[i];
    KitRect r = item_rect(b, i);
    bool down = b->pressed == i && b->hover == i;

    if (it->separator) {
        kit_fill(canvas, (KitRect){r.x + SEPARATOR_W / 2 - 1, r.y + 2, 1, r.h - 4}, KIT_ROLE_DARK);
        kit_fill(canvas, (KitRect){r.x + SEPARATOR_W / 2, r.y + 2, 1, r.h - 4}, KIT_ROLE_LIGHT);
        return;
    }
    kit_bevel(canvas, r, !down);
    kit_icon(canvas, r.x + (BUTTON_W - KIT_ICON_SIZE) / 2 + down, r.y + (BUTTON_H - KIT_ICON_SIZE) / 2 + down, it->icon,
             !it->enabled);
}

static void place_tooltip(KitIconBar *b, int32_t width, int32_t height)
{
    KitSize size;
    KitValue text = {KIT_VALUE_TEXT, 0, b->item[b->hover].tip};
    int32_t x = b->px + TIP_DX;
    int32_t y = b->py + TIP_DY;

    kit_set(b->tooltip, KIT_PROP_TEXT, &text);
    kit_measure(b->tooltip, &size);
    x = x + size.w > width ? width - size.w : x;
    y = y + size.h > height ? b->py - size.h - 2 : y;
    kit_place(b->tooltip, (KitRect){x < 0 ? 0 : x, y < 0 ? 0 : y, size.w, size.h});
    b->placed = true;
}

static void bar_draw(KitObject *self, KitCanvas *canvas)
{
    KitIconBar *b = (KitIconBar *)self;
    bool tip = b->shown && b->hover >= 0;
    KitRect saved = canvas->clip;

    kit_fill(canvas, self->area, KIT_ROLE_BAR);
    for (int32_t i = 0; i < b->count; i++) {
        draw_item(b, canvas, i);
    }
    if (tip && !b->placed) {
        place_tooltip(b, canvas->stride, canvas->height);
    }
    if (canvas->window) {
        b->window = canvas->window;
        kit_window_overlay(b->window, self, tip ? b->tooltip : NULL);
    } else if (tip) {
        canvas->clip = (KitRect){0, 0, canvas->stride, canvas->height};
        kit_draw(b->tooltip, canvas);
        canvas->clip = saved;
    }
}

static void tell(KitIconBar *b, uint32_t what, int32_t command)
{
    kit_notify_as(&b->base, what, command);
}

/* Takes the tooltip down, and off the window's overlay, marking the place it showed in. */
static void hide(KitIconBar *b)
{
    if (b->shown && b->placed) {
        kit_damage(b->tooltip->area);
    }
    kit_window_overlay(b->window, &b->base, NULL);
    b->shown = false;
    b->placed = false;
    b->ticks = 0;
}

/* Consumed over a button, and wherever the pointer left one. Only a change of button redraws. */
static bool bar_motion(KitIconBar *b, const KitEvent *e)
{
    int32_t over = item_at(b, e->x, e->y);
    bool changed = over != b->hover;

    b->px = e->x;
    b->py = e->y;
    if (!changed) {
        kit_damage((KitRect){0, 0, 0, 0});
        return over >= 0;
    }
    hide(b);
    b->hover = over;
    kit_damage(b->base.area);
    tell(b, KIT_CHANGED, over >= 0 ? b->item[over].command : KIT_NO_COMMAND);
    return true;
}

/* On a window the tooltip is placed and put on the overlay as it shows, as the bar itself may not
 * be drawn again; with none, the next draw places it within the canvas. */
static bool bar_timer(KitIconBar *b)
{
    if (b->hover < 0 || b->shown || ++b->ticks < SHOW_TICKS) {
        return false;
    }
    b->shown = true;
    if (b->window) {
        GuiWindow *g = kit_window_gui(b->window);
        place_tooltip(b, g->width, g->height);
        kit_window_overlay(b->window, &b->base, b->tooltip);
        kit_damage(b->tooltip->area);
    }
    return true;
}

static bool bar_button(KitIconBar *b, const KitEvent *e)
{
    int32_t at = item_at(b, e->x, e->y);

    if (e->pressed) {
        hide(b);
        b->pressed = at;
        kit_damage(b->base.area);
        return at >= 0;
    }
    if (b->pressed < 0) {
        return false;
    }
    int32_t armed = b->pressed;
    b->pressed = NONE;
    kit_damage(b->base.area);
    if (armed == at && b->item[at].enabled) {
        tell(b, KIT_CLICKED, b->item[at].command);
    }
    return true;
}

static bool bar_event(KitObject *self, const KitEvent *e)
{
    KitIconBar *b = (KitIconBar *)self;

    switch (e->kind) {
    case KIT_EV_MOTION:
        return bar_motion(b, e);
    case KIT_EV_TIMER:
        return bar_timer(b);
    case KIT_EV_BUTTON:
        return bar_button(b, e);
    default:
        return false;
    }
}

const KitClassTable kit_iconbar_class = {KIT_OBJECT_V2, "IconBar",   sizeof(KitIconBar), bar_init, bar_destroy,
                                         bar_measure,   0,           bar_draw,           bar_event, 0,
                                         0};

static Item *add_item(KitObject *bar)
{
    KitIconBar *b = (KitIconBar *)bar;

    if (!bar || bar->table != &kit_iconbar_class || b->count >= MAX_ITEMS) {
        return NULL;
    }
    return &b->item[b->count++];
}

int32_t kit_iconbar_add(KitObject *bar, uint32_t icon, int32_t command, const char *tip)
{
    Item *it = add_item(bar);

    if (!it) {
        return -1;
    }
    it->icon = icon;
    it->command = command;
    it->enabled = true;
    strncpy(it->tip, tip ? tip : "", TIP_MAX - 1);
    it->tip[TIP_MAX - 1] = '\0';
    return (int32_t)(it - ((KitIconBar *)bar)->item);
}

void kit_iconbar_separator(KitObject *bar)
{
    Item *it = add_item(bar);

    if (it) {
        it->separator = true;
    }
}

void kit_iconbar_enable(KitObject *bar, int32_t command, bool on)
{
    KitIconBar *b = (KitIconBar *)bar;

    if (!bar || bar->table != &kit_iconbar_class) {
        return;
    }
    for (int32_t i = 0; i < b->count; i++) {
        if (!b->item[i].separator && b->item[i].command == command) {
            b->item[i].enabled = on;
        }
    }
}
