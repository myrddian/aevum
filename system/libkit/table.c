/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "table_state.h"

#include <string.h>

#define DRAG 5  /* pixels from the press that make it a drag */
#define WHEEL_LINES 3
#define BUTTON_LEFT 1u
#define BUTTON_RIGHT 3u
#define KEY_ENTER 40u
#define KEY_HOME 74u
#define KEY_PAGE_UP 75u
#define KEY_END 77u
#define KEY_PAGE_DOWN 78u
#define KEY_DOWN 81u
#define KEY_UP 82u
#define KEY_PAD_ENTER 88u

static void bar_changed(KitObject *bar, uint32_t what, int32_t command, void *owner);

static void table_init(KitObject *self)
{
    KitTable *t = (KitTable *)self;

    t->selected = -1;
    t->marked = -1;
    t->sorted = -1;
    t->held = -1;
    kit_click_reset(&t->click);
    t->bar = kit_create("ScrollBar", bar_changed, t, 0);
}

static void table_destroy(KitObject *self)
{
    kit_destroy(((KitTable *)self)->bar);
}

/* Keeps top in range and brings the bar in line. */
static void sync(KitTable *t)
{
    KitRect a = kit_table_body(t);
    KitValue v = {KIT_VALUE_INT, 0, 0, 0};
    int32_t most = kit_table_overflows(t) ? t->count - kit_table_shown(t) : 0;

    t->top = t->top > most ? most : t->top;
    t->top = t->top < 0 ? 0 : t->top;
    v.number = (int32_t)((uint32_t)t->count << 16 | (uint32_t)kit_table_shown(t));
    kit_set(t->bar, KIT_PROP_RANGE, &v);
    v.number = t->top;
    kit_set(t->bar, KIT_PROP_VALUE, &v);
    kit_place(t->bar, (KitRect){a.x + a.w - TABLE_BAR_W, a.y, TABLE_BAR_W, a.h});
}

static void bar_changed(KitObject *bar, uint32_t what, int32_t command, void *owner)
{
    KitTable *t = owner;
    KitValue v;

    (void)command;
    if (what == KIT_CHANGED && kit_get(bar, KIT_PROP_VALUE, &v) == 0) {
        t->top = v.number;
    }
    kit_damage(t->base.area);
}

static void table_place(KitObject *self, KitRect area)
{
    (void)area;
    sync((KitTable *)self);
}

static void table_measure(KitObject *self, KitSize *wanted)
{
    (void)self;
    wanted->w = 16 * KIT_GLYPH_W;
    wanted->h = TABLE_HEAD_H + 4 * TABLE_ROW_H;
}

/* The row that shows item, or nothing when it is not shown. */
static KitRect row_rect(const KitTable *t, int32_t item)
{
    KitRect a = kit_table_body(t);
    int32_t r = item - t->top;

    if (item < 0 || r < 0 || r > kit_table_shown(t)) {
        return (KitRect){0, 0, 0, 0};
    }
    return (KitRect){a.x, a.y + r * TABLE_ROW_H, a.w, TABLE_ROW_H};
}

static void select(KitTable *t, int32_t row)
{
    int32_t top = t->top;

    kit_damage(row_rect(t, t->selected));
    t->selected = row;
    if (row >= 0 && row < t->top) {
        t->top = row;
    } else if (row >= t->top + kit_table_shown(t)) {
        t->top = row - kit_table_shown(t) + 1;
    }
    sync(t);
    kit_damage(t->top == top ? row_rect(t, row) : t->base.area);
}

static void choose(KitTable *t, int32_t row)
{
    if (row != t->selected) {
        select(t, row);
        kit_notify_as(&t->base, KIT_SELECTED, row);
    }
}

int32_t kit_table_row_at(KitObject *table, int32_t x, int32_t y)
{
    KitTable *t = (KitTable *)table;
    KitRect a;

    if (!table || table->table != &kit_table_class) {
        return -1;
    }
    a = kit_table_body(t);
    a.w -= kit_table_overflows(t) ? TABLE_BAR_W : 0;
    int32_t row = kit_inside(a, x, y) ? t->top + (y - a.y) / TABLE_ROW_H : -1;
    return row < t->count ? row : -1;
}

/* The left press on a row: on its open or shut icon, the second of two, or one that chooses. */
static void press_row(KitTable *t, const KitEvent *e, int32_t row)
{
    KitTableRow r = {0};
    int32_t x;

    t->source(t->base.owner, row, &r);
    x = kit_table_body(t).x + TABLE_PAD + r.depth * KIT_ICON_SIZE;
    if (r.twist != KIT_TWIST_NONE && e->x >= x && e->x < x + KIT_ICON_SIZE) {
        kit_click_reset(&t->click);
        kit_notify_as(&t->base, KIT_TOGGLED, row);
    } else if (kit_click_press(&t->click, row) && row == t->selected) {
        kit_notify_as(&t->base, KIT_ACTIVATED, row);
    } else {
        t->held = row;
        t->press_x = e->x;
        t->press_y = e->y;
        choose(t, row);
    }
}

static bool press(KitTable *t, const KitEvent *e)
{
    KitRect a = kit_table_body(t);
    int32_t row = kit_table_row_at(&t->base, e->x, e->y);

    kit_damage((KitRect){0, 0, 0, 0});
    if (kit_table_overflows(t) && e->x >= a.x + a.w - TABLE_BAR_W && e->y >= a.y) {
        return kit_event(t->bar, e);
    }
    if (e->y < a.y) {
        for (int32_t i = 0; i < t->column_count && e->code == BUTTON_LEFT; i++) {
            int32_t w;
            int32_t x = kit_table_column_at(t, i, &w);
            if (e->x >= x && e->x < x + w) {
                kit_notify_as(&t->base, KIT_HEADING, i);
            }
        }
    } else if (e->code == BUTTON_RIGHT) {
        choose(t, row);
        kit_notify_as(&t->base, KIT_CONTEXT, row);
    } else if (e->code == BUTTON_LEFT && row >= 0) {
        press_row(t, e, row);
    } else if (e->code == BUTTON_LEFT) {
        choose(t, -1);
    }
    return true;
}

static bool key(KitTable *t, uint32_t code)
{
    int32_t next = t->selected;

    switch (code) {
    case KEY_UP:
        next--;
        break;
    case KEY_DOWN:
        next++;
        break;
    case KEY_PAGE_UP:
        next -= kit_table_shown(t);
        break;
    case KEY_PAGE_DOWN:
        next += kit_table_shown(t);
        break;
    case KEY_HOME:
        next = 0;
        break;
    case KEY_END:
        next = t->count - 1;
        break;
    case KEY_ENTER:
    case KEY_PAD_ENTER:
        if (t->selected >= 0) {
            kit_notify_as(&t->base, KIT_ACTIVATED, t->selected);
        }
        return true;
    default:
        return false;
    }
    next = next >= t->count ? t->count - 1 : next;
    next = next < 0 && t->count ? 0 : next;
    kit_damage((KitRect){0, 0, 0, 0});
    choose(t, next);
    return true;
}

static bool motion(KitTable *t, const KitEvent *e)
{
    int32_t dx = e->x - t->press_x;
    int32_t dy = e->y - t->press_y;

    if (t->held < 0) {
        return kit_table_overflows(t) && kit_event(t->bar, e);
    }
    kit_damage((KitRect){0, 0, 0, 0});
    if (dx * dx + dy * dy > DRAG * DRAG) {
        int32_t row = t->held;
        t->held = -1;
        kit_click_reset(&t->click);
        kit_notify_as(&t->base, KIT_DRAGGED, row);
    }
    return true;
}

static bool table_event(KitObject *self, const KitEvent *e)
{
    KitTable *t = (KitTable *)self;

    switch (e->kind) {
    case KIT_EV_TIMER:
        kit_click_tick(&t->click);
        return false;
    case KIT_EV_WHEEL:
        if (!kit_inside(self->area, e->x, e->y)) {
            return false;
        }
        t->top -= (int32_t)e->code * WHEEL_LINES;
        sync(t);
        kit_damage(self->area);
        return true;
    case KIT_EV_BUTTON:
        if (e->pressed && kit_inside(self->area, e->x, e->y)) {
            return press(t, e);
        }
        t->held = -1;
        return kit_table_overflows(t) && kit_event(t->bar, e);
    case KIT_EV_MOTION:
        return motion(t, e);
    case KIT_EV_KEY:
        return e->pressed && key(t, e->code);
    default:
        return false;
    }
}

static int32_t table_get(KitObject *self, uint32_t property, KitValue *out)
{
    if (property != KIT_PROP_SELECTED) {
        return KIT_NO_PROPERTY;
    }
    out->type = KIT_VALUE_INT;
    out->number = ((KitTable *)self)->selected;
    return 0;
}

static int32_t table_set(KitObject *self, uint32_t property, const KitValue *value)
{
    KitTable *t = (KitTable *)self;

    if (property == KIT_PROP_SELECTED) {
        select(t, value->number >= 0 && value->number < t->count ? value->number : -1);
    } else if (property == KIT_PROP_ENABLED) {
        t->active = value->number != 0;
        kit_damage(row_rect(t, t->selected));
    } else {
        return KIT_NO_PROPERTY;
    }
    return 0;
}

const KitClassTable kit_table_class = {KIT_OBJECT_V2, "Table",     sizeof(KitTable), table_init,  table_destroy,
                                       table_measure, table_place, kit_table_draw,       table_event, table_get,
                                       table_set,     0};

void kit_table_rows(KitObject *table, KitTableSource source, int32_t count)
{
    KitTable *t = (KitTable *)table;

    if (table && table->table == &kit_table_class) {
        t->source = source;
        t->count = count > 0 ? count : 0;
        t->selected = t->selected < t->count ? t->selected : -1;
        t->marked = -1;
        t->held = t->held < t->count ? t->held : -1; /* a press that changed the rows may still become a drag */
        sync(t);
    }
}

void kit_table_columns(KitObject *table, const KitTableColumn *columns, int32_t count)
{
    KitTable *t = (KitTable *)table;

    if (table && table->table == &kit_table_class && count >= 0 && count <= KIT_TABLE_COLUMNS) {
        memcpy(t->columns, columns, (size_t)count * sizeof(*columns));
        t->column_count = count;
        sync(t);
    }
}

void kit_table_sorted(KitObject *table, int32_t column, bool descending)
{
    KitTable *t = (KitTable *)table;

    if (table && table->table == &kit_table_class) {
        t->sorted = column;
        t->descending = descending;
    }
}

KitRect kit_table_row_area(KitObject *table, int32_t row)
{
    if (!table || table->table != &kit_table_class) {
        return (KitRect){0, 0, 0, 0};
    }
    return row_rect((KitTable *)table, row);
}

void kit_table_mark(KitObject *table, int32_t row)
{
    KitTable *t = (KitTable *)table;

    if (table && table->table == &kit_table_class && row != t->marked) {
        kit_damage(row_rect(t, t->marked));
        t->marked = row;
        kit_damage(row_rect(t, row));
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
