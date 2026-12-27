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

#define LIST_MAX 128
#define TEXT_MAX 64
#define BAR_W 16
#define WHEEL_LINES 3
#define KEY_ENTER 40u
#define KEY_END 77u
#define KEY_HOME 74u
#define KEY_DOWN 81u
#define KEY_UP 82u

typedef struct {
    char text[TEXT_MAX];
    uint32_t icon;
} Item;

/* A column of 16 pixel rows, each an icon and a line of text. KIT_SELECTED and KIT_ACTIVATED reach
 * the owner with the item's index as the command. A ScrollBar that the list owns appears at the
 * right edge when the rows overflow. */
typedef struct {
    KitObject base;
    Item items[LIST_MAX];
    int32_t count, selected, top;
    KitObject *bar;
    KitClick click;
} KitList;

static void bar_changed(KitObject *bar, uint32_t what, int32_t command, void *owner);

static void list_init(KitObject *self)
{
    KitList *l = (KitList *)self;

    l->selected = -1;
    kit_click_reset(&l->click);
    l->bar = kit_create("ScrollBar", bar_changed, l, 0);
}

static void list_destroy(KitObject *self)
{
    kit_destroy(((KitList *)self)->bar);
}

static int32_t rows_shown(const KitList *l)
{
    int32_t n = l->base.area.h / KIT_ROW_H;
    return n > 0 ? n : 1;
}

static bool overflows(const KitList *l)
{
    return l->count > rows_shown(l);
}

static int32_t max_top(const KitList *l)
{
    return overflows(l) ? l->count - rows_shown(l) : 0;
}

/* Keeps top in range and brings the bar in line, placing it when it shows. */
static void sync(KitList *l)
{
    KitRect a = l->base.area;
    KitValue v = {KIT_VALUE_INT, 0, 0};

    l->top = l->top > max_top(l) ? max_top(l) : l->top;
    l->top = l->top < 0 ? 0 : l->top;
    v.number = (int32_t)((uint32_t)l->count << 16 | (uint32_t)rows_shown(l));
    kit_set(l->bar, KIT_PROP_RANGE, &v);
    v.number = l->top;
    kit_set(l->bar, KIT_PROP_VALUE, &v);
    kit_place(l->bar, (KitRect){a.x + a.w - BAR_W, a.y, BAR_W, a.h});
}

static void bar_changed(KitObject *bar, uint32_t what, int32_t command, void *owner)
{
    KitList *l = owner;
    KitValue v;

    (void)command;
    if (what == KIT_CHANGED && kit_get(bar, KIT_PROP_VALUE, &v) == 0) {
        l->top = v.number;
    }
    kit_damage(l->base.area);
}

static void list_place(KitObject *self, KitRect area)
{
    (void)area;
    sync((KitList *)self);
}

static void list_measure(KitObject *self, KitSize *wanted)
{
    (void)self;
    wanted->w = 16 * KIT_GLYPH_W;
    wanted->h = 4 * KIT_ROW_H;
}

static void draw_row(const KitList *l, KitCanvas *canvas, int32_t item, int32_t y)
{
    KitRect a = l->base.area;
    bool chosen = item == l->selected;
    int32_t width = a.w - (overflows(l) ? BAR_W : 0);
    uint8_t back = chosen ? KIT_ROLE_SELECT : KIT_ROLE_PANE;

    kit_fill(canvas, (KitRect){a.x, y, width, KIT_ROW_H}, back);
    kit_icon(canvas, a.x, y, l->items[item].icon, false);
    kit_text(canvas, a.x + KIT_ICON_SIZE + 2, y, l->items[item].text, chosen ? KIT_ROLE_SELECT_INK : KIT_ROLE_PANE_INK,
             back);
}

static void list_draw(KitObject *self, KitCanvas *canvas)
{
    KitList *l = (KitList *)self;
    KitRect saved = kit_clip_enter(canvas, self->area);

    kit_fill(canvas, self->area, KIT_ROLE_PANE);
    for (int32_t i = 0; i < rows_shown(l) + 1 && l->top + i < l->count; i++) {
        draw_row(l, canvas, l->top + i, self->area.y + i * KIT_ROW_H);
    }
    if (overflows(l)) {
        kit_draw(l->bar, canvas);
    }
    canvas->clip = saved;
}

/* Scrolls just far enough to show the selected item. */
static void reveal(KitList *l)
{
    if (l->selected < l->top) {
        l->top = l->selected;
    } else if (l->selected >= l->top + rows_shown(l)) {
        l->top = l->selected - rows_shown(l) + 1;
    }
    sync(l);
}

static void choose(KitList *l, int32_t item)
{
    l->selected = item;
    reveal(l);
    kit_notify_as(&l->base, KIT_SELECTED, item);
}

static bool press(KitList *l, const KitEvent *e)
{
    int32_t item = l->top + (e->y - l->base.area.y) / KIT_ROW_H;

    if (overflows(l) && e->x >= l->base.area.x + l->base.area.w - BAR_W) {
        return kit_event(l->bar, e);
    }
    if (item >= l->count) {
        return true;
    }
    if (kit_click_press(&l->click, item) && item == l->selected) {
        kit_notify_as(&l->base, KIT_ACTIVATED, item);
    } else {
        choose(l, item);
    }
    return true;
}

static bool key(KitList *l, uint32_t code)
{
    int32_t next = l->selected;

    if (l->count == 0) {
        return code == KEY_UP || code == KEY_DOWN || code == KEY_HOME || code == KEY_END || code == KEY_ENTER;
    }
    switch (code) {
    case KEY_UP:
        next = l->selected > 0 ? l->selected - 1 : 0;
        break;
    case KEY_DOWN:
        next = l->selected < l->count - 1 ? l->selected + 1 : l->selected;
        break;
    case KEY_HOME:
        next = 0;
        break;
    case KEY_END:
        next = l->count - 1;
        break;
    case KEY_ENTER:
        if (l->selected >= 0) {
            kit_notify_as(&l->base, KIT_ACTIVATED, l->selected);
        }
        return true;
    default:
        return false;
    }
    if (next >= 0 && next != l->selected) {
        choose(l, next);
    }
    return true;
}

static bool list_handle(KitObject *self, const KitEvent *e)
{
    KitList *l = (KitList *)self;

    if (e->kind == KIT_EV_TIMER) {
        kit_click_tick(&l->click);
        return false;
    }
    if (e->kind == KIT_EV_WHEEL && kit_inside(self->area, e->x, e->y)) {
        l->top -= (int32_t)e->code * WHEEL_LINES;
        sync(l);
        return true;
    }
    if (e->kind == KIT_EV_BUTTON && e->pressed && kit_inside(self->area, e->x, e->y)) {
        return press(l, e);
    }
    if ((e->kind == KIT_EV_BUTTON || e->kind == KIT_EV_MOTION) && overflows(l)) {
        return kit_event(l->bar, e);
    }
    return e->kind == KIT_EV_KEY && e->pressed && key(l, e->code);
}

/* The row that shows item, or nothing when it is not shown. */
static KitRect row_rect(const KitList *l, int32_t item)
{
    int32_t r = item - l->top;

    if (item < 0 || r < 0 || r >= rows_shown(l)) {
        return (KitRect){0, 0, 0, 0};
    }
    return (KitRect){l->base.area.x, l->base.area.y + r * KIT_ROW_H, l->base.area.w, KIT_ROW_H};
}

/* What the list consumes redraws the rows of the old and new selection when it did not scroll, and
 * otherwise its whole area. A scroll by the bar has marked the area already. */
static bool list_event(KitObject *self, const KitEvent *e)
{
    KitList *l = (KitList *)self;
    int32_t top = l->top;
    int32_t selected = l->selected;
    bool consumed = list_handle(self, e);

    if (consumed && l->top == top) {
        kit_damage(row_rect(l, selected));
        kit_damage(row_rect(l, l->selected));
    } else if (consumed) {
        kit_damage(self->area);
    }
    return consumed;
}

static int32_t list_get(KitObject *self, uint32_t property, KitValue *out)
{
    if (property != KIT_PROP_SELECTED) {
        return KIT_NO_PROPERTY;
    }
    out->type = KIT_VALUE_INT;
    out->number = ((KitList *)self)->selected;
    return 0;
}

static int32_t list_set(KitObject *self, uint32_t property, const KitValue *value)
{
    KitList *l = (KitList *)self;

    if (property != KIT_PROP_SELECTED) {
        return KIT_NO_PROPERTY;
    }
    l->selected = value->number >= 0 && value->number < l->count ? value->number : -1;
    if (l->selected >= 0) {
        reveal(l);
    }
    return 0;
}

void kit_list_clear(KitObject *list)
{
    KitList *l = (KitList *)list;

    if (!list || list->table != &kit_list_class) {
        return;
    }
    l->count = 0;
    l->selected = -1;
    l->top = 0;
    kit_click_reset(&l->click);
    sync(l);
}

int32_t kit_list_add(KitObject *list, const char *text, uint32_t icon)
{
    KitList *l = (KitList *)list;

    if (!list || list->table != &kit_list_class || l->count >= LIST_MAX) {
        return -1;
    }
    strncpy(l->items[l->count].text, text ? text : "", TEXT_MAX - 1);
    l->items[l->count].text[TEXT_MAX - 1] = '\0';
    l->items[l->count].icon = icon;
    l->count++;
    sync(l);
    return l->count - 1;
}

const KitClassTable kit_list_class = {KIT_OBJECT_V2, "List",    sizeof(KitList), list_init, list_destroy,
                                      list_measure,  list_place, list_draw,      list_event, list_get,
                                      list_set};
