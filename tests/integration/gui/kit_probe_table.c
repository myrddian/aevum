/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include <aevum.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* Table on an in-memory canvas, and Popup, which needs a window. The table is 202 x 112: an edge of one
 * pixel, a heading of 20 and five rows of 18, with a scroll bar once there are more. */

#define CW 202
#define CH 112
#define ROW 18
#define HEAD 21 /* where the rows begin */
#define LEFT 1u
#define RIGHT 3u
#define KEY_ENTER 40u
#define KEY_ESCAPE 41u
#define KEY_HOME 74u
#define KEY_END 77u
#define KEY_PAGE_DOWN 78u
#define KEY_DOWN 81u
#define KEY_UP 82u

static int32_t told[16];
static int32_t last;
static int32_t asked; /* the furthest row the table asked for */

static void note(KitObject *o, uint32_t what, int32_t command, void *owner)
{
    (void)o;
    (void)owner;
    if (what < 16) {
        told[what]++;
        last = command;
    }
}

static void row_of(void *owner, int32_t row, KitTableRow *out)
{
    (void)owner;
    asked = row > asked ? row : asked;
    out->cell[0] = "NAME";
    out->cell[1] = "12";
    out->icon = KIT_ICON_NONE;
    out->tree = true;
    out->depth = row == 1;
    out->twist = row == 1 ? KIT_TWIST_SHUT : KIT_TWIST_NONE;
}

static void reset(void)
{
    memset(told, 0, sizeof told);
    last = -99;
    asked = -1;
}

/* Whether what was told once, with command, and nothing else was. */
static bool only(uint32_t what, int32_t command)
{
    int32_t sum = 0;

    for (int32_t i = 0; i < 16; i++) {
        sum += told[i];
    }
    bool ok = sum == 1 && told[what] == 1 && last == command;
    reset();
    return ok;
}

static void event(KitObject *o, uint32_t kind, int32_t x, int32_t y, uint32_t code, bool pressed)
{
    KitEvent e;

    memset(&e, 0, sizeof e);
    e.kind = kind;
    e.x = x;
    e.y = y;
    e.code = code;
    e.pressed = pressed;
    kit_event(o, &e);
}

static void press(KitObject *o, int32_t x, int32_t row, uint32_t button)
{
    event(o, KIT_EV_BUTTON, x, HEAD + row * ROW + 9, button, true);
    event(o, KIT_EV_BUTTON, x, HEAD + row * ROW + 9, button, false);
}

static void tap(KitObject *o, uint32_t code)
{
    event(o, KIT_EV_KEY, 0, 0, code, true);
}

static int32_t selected(KitObject *o)
{
    KitValue v = {KIT_VALUE_INT, 0, 0, 0};

    kit_get(o, KIT_PROP_SELECTED, &v);
    return v.number;
}

static KitObject *table(int32_t count)
{
    static const KitTableColumn columns[] = {{"Name", 0, false}, {"Size", 60, true}};
    KitObject *t = kit_create("Table", note, 0, 0);

    kit_place(t, (KitRect){0, 0, CW, CH});
    kit_table_columns(t, columns, 2);
    kit_table_rows(t, row_of, count);
    reset();
    return t;
}

static void check_table_keys(void)
{
    KitObject *t = table(100);

    tap(t, KEY_DOWN);
    bool ok = only(KIT_SELECTED, 0);
    tap(t, KEY_UP); /* already at the top */
    ok = ok && told[KIT_SELECTED] == 0;
    tap(t, KEY_PAGE_DOWN);
    ok = ok && only(KIT_SELECTED, 5) && kit_table_row_at(t, 20, HEAD + 4 * ROW) == 5;
    tap(t, KEY_END);
    ok = ok && only(KIT_SELECTED, 99) && kit_table_row_at(t, 20, HEAD) == 95;
    tap(t, KEY_ENTER);
    ok = ok && only(KIT_ACTIVATED, 99);
    tap(t, KEY_HOME);
    ok = ok && only(KIT_SELECTED, 0) && kit_table_row_at(t, 20, HEAD) == 0;
    report("table_keys", ok, "a key chose or showed the wrong row");
    kit_destroy(t);
    t = table(0);
    tap(t, KEY_DOWN);
    tap(t, KEY_END);
    tap(t, KEY_ENTER);
    press(t, 20, 0, LEFT);
    report("table_empty", selected(t) == -1 && told[KIT_ACTIVATED] == 0 && asked == -1, "an empty table has a row");
    kit_destroy(t);
}

static void check_table_press(void)
{
    KitObject *t = table(3);

    press(t, 60, 2, LEFT);
    bool ok = only(KIT_SELECTED, 2);
    press(t, 60, 2, LEFT);
    ok = ok && only(KIT_ACTIVATED, 2);
    press(t, 60, 0, LEFT);
    ok = ok && only(KIT_SELECTED, 0);
    press(t, 60, 4, LEFT); /* below the rows */
    ok = ok && only(KIT_SELECTED, -1);
    report("table_press", ok, "a press, a second one or one below the rows");
    press(t, 4 + KIT_ICON_SIZE + 8, 1, LEFT);
    ok = only(KIT_TOGGLED, 1) && selected(t) == -1;
    press(t, 60, 1, RIGHT);
    ok = ok && told[KIT_SELECTED] == 1 && told[KIT_CONTEXT] == 1 && last == 1;
    press(t, 60, 4, RIGHT);
    ok = ok && told[KIT_CONTEXT] == 2 && last == -1 && selected(t) == -1;
    report("table_twist_context", ok, "the open icon or a right press");
    reset();
    event(t, KIT_EV_BUTTON, 170, 10, LEFT, true);
    ok = only(KIT_HEADING, 1);
    event(t, KIT_EV_BUTTON, 30, 10, LEFT, true);
    report("table_heading", ok && only(KIT_HEADING, 0), "a press on a heading");
    kit_destroy(t);
}

static void check_table_drag(void)
{
    KitObject *t = table(4);

    event(t, KIT_EV_BUTTON, 60, HEAD + ROW * 3 + 9, LEFT, true);
    event(t, KIT_EV_MOTION, 62, HEAD + ROW * 3 + 11, 0, false);
    bool ok = only(KIT_SELECTED, 3); /* too small a move */
    kit_table_rows(t, row_of, 5); /* the press changed the rows, as in a tree that opens */
    event(t, KIT_EV_MOTION, 70, HEAD + ROW * 3 + 9, 0, false);
    event(t, KIT_EV_MOTION, 90, HEAD + ROW * 3 + 9, 0, false);
    ok = ok && only(KIT_DRAGGED, 3);
    event(t, KIT_EV_BUTTON, 60, HEAD + ROW * 3 + 9, LEFT, true);
    kit_table_rows(t, row_of, 2); /* the held row went */
    reset();
    event(t, KIT_EV_MOTION, 90, HEAD + ROW * 3 + 9, 0, false);
    report("table_drag", ok && told[KIT_DRAGGED] == 0 && selected(t) == -1, "a drag, or one of a row that went");
    kit_destroy(t);
}

static void check_table_draws(void)
{
    static uint8_t pixels[CW * CH];
    static struct KitTheme theme;
    KitObject *t = table(1000);

    for (int32_t i = 0; i < KIT_ROLES; i++) {
        theme.role[i] = (uint8_t)(10 + i);
    }
    KitCanvas c = {pixels, CW, CH, {0, 0, CW, CH}, &theme};
    kit_draw(t, &c);
    KitRect at = kit_table_row_area(t, 2);
    KitRect none = kit_table_row_area(t, 500);
    KitRect gone = kit_table_row_area(t, -1);
    bool ok = asked < 7 && at.y == HEAD + 2 * ROW && at.h == ROW && none.h == 0 && gone.h == 0;
    report("table_draws", ok, "rows that do not show were asked for, or a row's area");
    kit_destroy(t);
}

void check_table(void)
{
    check_table_keys();
    check_table_press();
    check_table_drag();
    check_table_draws();
}

/* The items: 0 One, 1 a line, 2 Two (disabled), 3 Three, 24 pixels each and the line 9, from 4 on. */
static KitObject *popup(KitWindow *kw, int32_t x, int32_t y)
{
    static const KitPopupItem items[] = {{"One", KIT_ICON_NONE, 11, false},
                                         {"", KIT_ICON_NONE, 0, false},
                                         {"Two", KIT_ICON_NONE, 12, true},
                                         {"Three", KIT_ICON_NONE, 13, false}};
    KitObject *p = kit_popup_open(kw, items, 4, x, y, note, 0);

    kit_place(p, (KitRect){0, 0, 400, 304});
    reset();
    return p;
}

static void click(KitObject *o, int32_t x, int32_t y)
{
    event(o, KIT_EV_BUTTON, x, y, LEFT, true);
}

void check_popup(void)
{
    KitWindow *kw = kit_window_open("Kit popup", 400, 304, 320, 200);

    if (!kw) {
        report("popup_press", false, "kit_window_open");
        return;
    }
    KitObject *p = popup(kw, 40, 40);
    event(p, KIT_EV_BUTTON, 40, 40, RIGHT, false); /* the release of the press that opened it */
    click(p, 60, 40 + 4 + 24 + 9 + 12);             /* disabled */
    bool ok = told[KIT_ACTIVATED] == 0 && told[KIT_CLOSED] == 0;
    click(p, 60, 40 + 4 + 12);
    ok = ok && only(KIT_ACTIVATED, 11);
    kit_destroy(p);
    p = popup(kw, 390, 300); /* moved to fit */
    click(p, 380, 304 - 4 - 12);
    ok = ok && only(KIT_ACTIVATED, 13);
    kit_destroy(p);
    p = popup(kw, 40, 40);
    click(p, 300, 200);
    report("popup_press", ok && only(KIT_CLOSED, 0), "a press on an item, a disabled one or beside the menu");
    kit_destroy(p);
    p = popup(kw, 40, 40);
    tap(p, KEY_ENTER); /* nothing is lit yet */
    ok = told[KIT_ACTIVATED] == 0;
    tap(p, KEY_DOWN);
    tap(p, KEY_DOWN); /* past the line and the disabled item */
    tap(p, KEY_ENTER);
    ok = ok && only(KIT_ACTIVATED, 13);
    kit_destroy(p);
    p = popup(kw, 40, 40);
    tap(p, KEY_UP);
    tap(p, KEY_ESCAPE);
    report("popup_keys", ok && only(KIT_CLOSED, 0), "Down, Enter or Escape in a menu");
    kit_destroy(p);
    kit_window_close(kw);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
