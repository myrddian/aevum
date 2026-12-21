/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include <cons32.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* Tree, List and TextField on an in-memory canvas. Pointer events carry their own x and y. The
 * canvas is wider than any view, and the columns beside a view must stay untouched. */

#define CW 200
#define CH 100
#define BASE 10
#define OPEN_MARK 97
#define SHUT_MARK 96
#define UNTOUCHED 250
#define KEY_ENTER 40u
#define KEY_END 77u
#define KEY_HOME 74u
#define KEY_RIGHT 79u
#define KEY_LEFT 80u
#define KEY_DOWN 81u
#define KEY_BACKSPACE 42u

static uint8_t pixels[CW * CH];
static uint8_t atlas[KIT_ICONS * KIT_ICON_SIZE * KIT_ICON_SIZE];
static struct KitTheme theme;

static KitCanvas canvas(void)
{
    for (int i = 0; i < KIT_ROLES; i++) {
        theme.role[i] = (uint8_t)(BASE + i);
    }
    memset(pixels, UNTOUCHED, sizeof pixels);
    memset(atlas, 0, sizeof atlas);
    atlas[KIT_ICON_TREE_OPEN * 256 + 5 * KIT_ICON_SIZE + 5] = OPEN_MARK;
    atlas[KIT_ICON_TREE_SHUT * 256 + 5 * KIT_ICON_SIZE + 5] = SHUT_MARK;
    theme.icons = atlas;
    theme.icon_count = KIT_ICONS;
    KitCanvas c = {pixels, CW, CH, {0, 0, CW, CH}, &theme};
    return c;
}

static int selects, activates, changes;
static int32_t last_select, last_activate;

static void note(KitObject *o, uint32_t what, int32_t command, void *owner)
{
    (void)o;
    (void)owner;
    selects += what == KIT_SELECTED;
    activates += what == KIT_ACTIVATED;
    changes += what == KIT_CHANGED;
    if (what == KIT_SELECTED) {
        last_select = command;
    } else if (what == KIT_ACTIVATED) {
        last_activate = command;
    }
}

static void reset(void)
{
    selects = 0;
    activates = 0;
    changes = 0;
    last_select = -99;
    last_activate = -99;
}

static void send(KitObject *o, KitEventKind kind, int32_t x, int32_t y, uint32_t code, bool pressed)
{
    KitEvent e = {kind, x, y, code, pressed};
    kit_event(o, &e);
}

static void press(KitObject *o, int32_t x, int32_t y)
{
    send(o, KIT_EV_BUTTON, x, y, 1, true);
    send(o, KIT_EV_BUTTON, x, y, 1, false);
}

static void tick(KitObject *o)
{
    send(o, KIT_EV_TIMER, 0, 0, 0, false);
}

static void key(KitObject *o, uint32_t code)
{
    send(o, KIT_EV_KEY, 0, 0, code, true);
}

static void type(KitObject *o, const char *s)
{
    for (; *s; s++) {
        send(o, KIT_EV_CHAR, 0, 0, (uint32_t)(unsigned char)*s, false);
    }
}

static int32_t selected(KitObject *o)
{
    KitValue v = {0, -77, 0};
    kit_get(o, KIT_PROP_SELECTED, &v);
    return v.number;
}

static const char *text_of(KitObject *o)
{
    KitValue v = {0, 0, 0};
    return kit_get(o, KIT_PROP_TEXT, &v) == 0 && v.text ? v.text : "";
}

/* A root A holding a1 and a2, and a root B. Commands 10, 11, 12 and 20. */
static KitObject *tree_of(void)
{
    KitObject *t = kit_create("Tree", note, 0, 0);
    int32_t a = kit_tree_add(t, -1, "A", KIT_ICON_FOLDER, 10);
    kit_tree_add(t, a, "a1", KIT_ICON_FILE, 11);
    kit_tree_add(t, a, "a2", KIT_ICON_FILE, 12);
    kit_tree_add(t, -1, "B", KIT_ICON_FILE, 20);
    kit_place(t, (KitRect){0, 0, 120, 64});
    reset();
    return t;
}

static void check_tree_expand(void)
{
    KitObject *t = tree_of();
    KitCanvas c = canvas();
    kit_draw(t, &c);
    bool ok = pixels[5 * CW + 5] == SHUT_MARK;
    press(t, 4, 4); /* the shut icon of A */
    kit_draw(t, &c);
    ok = ok && pixels[5 * CW + 5] == OPEN_MARK;
    press(t, 60, 20); /* row 1 is now a1 */
    ok = ok && selects == 2 && last_select == 11 && selected(t) == 1;
    press(t, 60, 52); /* row 3 is B */
    ok = ok && last_select == 20;
    kit_tree_expand(t, 0, false);
    press(t, 60, 20); /* row 1 is B again */
    ok = ok && last_select == 20 && kit_tree_add(t, 9, "x", 0, 1) == -1;
    kit_draw(t, &c);
    ok = ok && pixels[5 * CW + 125] == UNTOUCHED && pixels[70 * CW + 5] == UNTOUCHED;
    report("tree_expand", ok, "icon and rows follow expand");
    kit_destroy(t);
}

static void check_tree_activate_double(void)
{
    KitObject *t = tree_of();
    press(t, 60, 4);
    press(t, 60, 4);
    bool ok = selects == 1 && activates == 1 && last_activate == 10;
    press(t, 60, 20);
    tick(t);
    press(t, 60, 20); /* one tick between: still a double click */
    ok = ok && activates == 2 && last_activate == 20;
    key(t, KEY_ENTER);
    ok = ok && activates == 3 && last_activate == 20;
    report("tree_activate_double", ok, "double click and Enter activate");
    kit_destroy(t);
}

static void check_tree_single(void)
{
    KitObject *t = tree_of();
    press(t, 60, 4);
    bool ok = selects == 1 && activates == 0 && last_select == 10;
    tick(t);
    tick(t);
    press(t, 60, 4); /* too slow */
    ok = ok && activates == 0 && selects == 2;
    press(t, 60, 20);
    press(t, 60, 4); /* a different row */
    ok = ok && activates == 0;
    report("tree_single_no_activate", ok, "one press only selects");
    kit_destroy(t);
}

static KitObject *list_of(int items)
{
    KitObject *l = kit_create("List", note, 0, 0);
    char name[8] = "item0";
    for (int i = 0; i < items; i++) {
        name[4] = (char)('0' + i);
        kit_list_add(l, name, KIT_ICON_FILE);
    }
    kit_place(l, (KitRect){0, 0, 100, 48});
    reset();
    return l;
}

static void check_list_scroll(void)
{
    KitObject *l = list_of(10);
    KitCanvas c = canvas();
    send(l, KIT_EV_WHEEL, 20, 20, (uint32_t)-1, false); /* one notch down */
    press(l, 20, 4); /* row 0 now holds item 3 */
    bool ok = last_select == 3 && selected(l) == 3;
    press(l, 92, 44); /* the bar's down arrow */
    press(l, 20, 4);
    ok = ok && last_select == 4;
    key(l, KEY_END);
    ok = ok && selected(l) == 9;
    press(l, 20, 36); /* row 2 of the last page */
    ok = ok && last_select == 9;
    kit_list_clear(l);
    kit_list_add(l, "only", 0);
    press(l, 20, 4);
    press(l, 20, 4);
    ok = ok && last_activate == 0;
    kit_draw(l, &c);
    ok = ok && pixels[10 * CW + 100] == UNTOUCHED && pixels[48 * CW + 5] == UNTOUCHED;
    report("list_scroll", ok, "wheel, bar and keys scroll");
    kit_destroy(l);
}

static void check_text_edit(void)
{
    KitObject *f = kit_create("TextField", note, 0, 0);
    kit_place(f, (KitRect){0, 0, 84, 20});
    reset();
    type(f, "ab");
    key(f, KEY_LEFT);
    type(f, "X");
    bool ok = strcmp(text_of(f), "aXb") == 0 && changes == 3;
    key(f, KEY_HOME);
    key(f, 76); /* Delete */
    ok = ok && strcmp(text_of(f), "Xb") == 0;
    key(f, KEY_END);
    key(f, KEY_BACKSPACE);
    key(f, KEY_RIGHT);
    ok = ok && strcmp(text_of(f), "X") == 0;
    key(f, KEY_ENTER);
    ok = ok && activates == 1;
    KitValue v = {KIT_VALUE_TEXT, 0, "hello"};
    kit_set(f, KIT_PROP_TEXT, &v);
    ok = ok && strcmp(text_of(f), "hello") == 0;
    report("text_edit", ok, "insert, move, delete");
    kit_destroy(f);
}

static int accent_in_field(void)
{
    int n = 0;
    for (int y = 0; y < 20; y++) {
        for (int x = 0; x < 84; x++) {
            n += pixels[y * CW + x] == BASE + KIT_ROLE_ACCENT;
        }
    }
    return n;
}

static void check_text_overflow(void)
{
    KitObject *f = kit_create("TextField", note, 0, 0);
    KitCanvas c = canvas();
    kit_place(f, (KitRect){0, 0, 84, 20});
    for (int i = 0; i < 127; i++) {
        type(f, "m");
    }
    bool ok = strlen(text_of(f)) == 127;
    type(f, "zzzzz");
    ok = ok && strlen(text_of(f)) == 127;
    kit_draw(f, &c);
    ok = ok && accent_in_field() == KIT_GLYPH_H;
    key(f, KEY_HOME);
    kit_draw(f, &c);
    ok = ok && accent_in_field() == KIT_GLYPH_H;
    key(f, KEY_END);
    ok = ok && pixels[5 * CW + 84] == UNTOUCHED && pixels[20 * CW + 5] == UNTOUCHED;
    KitValue v = {KIT_VALUE_TEXT, 0, "0123456789012345678901234567890123456789012345678901234567890123456789"
                                     "012345678901234567890123456789012345678901234567890123456789"};
    kit_set(f, KIT_PROP_TEXT, &v);
    ok = ok && strlen(text_of(f)) == 127;
    report("text_overflow", ok, "127 bytes, caret stays visible");
    kit_destroy(f);
}

static void check_text_set_before_place(void)
{
    KitObject *f = kit_create("TextField", note, 0, 0);
    KitCanvas c = canvas();
    KitValue v = {KIT_VALUE_TEXT, 0, "hello"};
    kit_set(f, KIT_PROP_TEXT, &v);
    kit_place(f, (KitRect){0, 0, 84, 20});
    kit_draw(f, &c);
    int ink = 0;
    for (int y = 0; y < 20; y++) {
        for (int x = 0; x < 84; x++) {
            ink += pixels[y * CW + x] == BASE + KIT_ROLE_PANE_INK;
        }
    }
    report("text_set_before_place", ink > 0, "text drawn after placement");
    kit_destroy(f);
}

static void check_empty_keys(void)
{
    KitObject *l = kit_create("List", note, 0, 0);
    KitObject *t = kit_create("Tree", note, 0, 0);
    kit_place(l, (KitRect){0, 0, 100, 48});
    kit_place(t, (KitRect){0, 0, 100, 48});
    reset();
    uint32_t keys[5] = {82, KEY_DOWN, KEY_HOME, KEY_END, KEY_ENTER};
    for (int i = 0; i < 5; i++) {
        key(l, keys[i]);
        key(t, keys[i]);
    }
    bool ok = selects == 0 && activates == 0 && selected(l) == -1 && selected(t) == -1;
    report("empty_keys", ok, "no phantom selection");
    kit_destroy(l);
    kit_destroy(t);
}

void check_views(void)
{
    check_text_set_before_place();
    check_empty_keys();
    check_tree_expand();
    check_tree_activate_double();
    check_tree_single();
    check_list_scroll();
    check_text_edit();
    check_text_overflow();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
