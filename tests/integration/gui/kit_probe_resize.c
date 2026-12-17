// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* Every built-in class placed into areas smaller than anything it is meant for must not draw
 * outside them, on an in-memory canvas of 400 x 300 that is filled with a value no role uses. */

#define CW 400
#define CH 300
#define SENTINEL 0xEE
#define BASE 10

static uint8_t pixels[CW * CH];
static uint8_t atlas[KIT_ICONS * KIT_ICON_SIZE * KIT_ICON_SIZE];
static struct KitTheme theme;

static KitObject *label(const char *text)
{
    KitObject *o = kit_create("Label", 0, 0, 0);
    KitValue v = {KIT_VALUE_TEXT, 0, text};

    kit_set(o, KIT_PROP_TEXT, &v);
    return o;
}

static KitObject *with_stack(void)
{
    KitObject *o = kit_create("Stack", 0, 0, 0);

    kit_stack_add(o, label("First child"), 50);
    kit_stack_add(o, label("Second child"), 0);
    return o;
}

static KitObject *with_split(void)
{
    KitObject *o = kit_create("Split", 0, 0, 0);

    kit_split_set(o, label("Left side"), label("Right side"), false, 500);
    return o;
}

static KitObject *with_tabs(void)
{
    KitObject *o = kit_create("Tabs", 0, 0, 0);

    kit_tabs_add(o, "One", label("Page one"), true);
    kit_tabs_add(o, "Two", label("Page two"), false);
    return o;
}

static KitObject *with_text(const char *class_name, const char *text)
{
    KitObject *o = kit_create(class_name, 0, 0, 0);
    KitValue v = {KIT_VALUE_TEXT, 0, text};

    kit_set(o, KIT_PROP_TEXT, &v);
    return o;
}

static KitObject *with_iconbar(void)
{
    KitObject *o = kit_create("IconBar", 0, 0, 0);

    kit_iconbar_add(o, KIT_ICON_OPEN, 1, "Open");
    kit_iconbar_separator(o);
    kit_iconbar_add(o, KIT_ICON_SAVE, 2, "Save");
    return o;
}

static KitObject *with_scrollbar(void)
{
    KitObject *o = kit_create("ScrollBar", 0, 0, 0);
    KitValue v = {KIT_VALUE_INT, 100 << 16 | 10, 0};

    kit_set(o, KIT_PROP_RANGE, &v);
    return o;
}

static KitObject *with_status(void)
{
    KitObject *o = kit_create("StatusLine", 0, 0, 0);

    kit_status_text(o, "Ready for work");
    kit_status_field(o, 0, "Ln 1");
    kit_status_field(o, 2, "UTF-8");
    return o;
}

static KitObject *with_tree(void)
{
    KitObject *o = kit_create("Tree", 0, 0, 0);
    int32_t root = kit_tree_add(o, -1, "Root", KIT_ICON_FOLDER, 1);

    kit_tree_add(o, root, "Leaf", KIT_ICON_FILE, 2);
    kit_tree_expand(o, root, true);
    return o;
}

static KitObject *with_list(void)
{
    KitObject *o = kit_create("List", 0, 0, 0);

    for (int i = 0; i < 30; i++) {
        kit_list_add(o, "An item", KIT_ICON_FILE);
    }
    return o;
}

static KitObject *build(int which)
{
    switch (which) {
    case 0: return with_stack();
    case 1: return with_split();
    case 2: return with_tabs();
    case 3: return label("A label that is long");
    case 4: return with_text("Button", "Press");
    case 5: return with_iconbar();
    case 6: return with_text("Tooltip", "A tip");
    case 7: return with_scrollbar();
    case 8: return with_status();
    case 9: return with_tree();
    case 10: return with_list();
    case 11: return with_text("TextField", "Some edited text");
    case 12: return kit_create("Dialog", 0, 0, 0);
    default: return kit_create("FilePicker", 0, 0, 0);
    }
}

static const char *const names[] = {"Stack",     "Split", "Tabs", "Label", "Button", "IconBar", "Tooltip",
                                    "ScrollBar", "Status", "Tree", "List", "TextField", "Dialog", "FilePicker"};
#define CLASSES 14

/* Counts the bytes of row y between x0 and x1 that differ from the sentinel. A whole row is read
 * a word at a time, as the emulated machine takes long over 120000 single bytes. */
static int differing(int32_t y, int32_t x0, int32_t x1)
{
    const uint32_t *words = (const uint32_t *)&pixels[y * CW];
    int n = 0;

    if (x0 == 0 && x1 == CW) {
        for (int32_t i = 0; i < CW / 4; i++) {
            n += words[i] != 0xEEEEEEEEu;
        }
        return n;
    }
    for (int32_t x = x0; x < x1; x++) {
        n += pixels[y * CW + x] != SENTINEL;
    }
    return n;
}

/* Pixels that differ from the sentinel outside r. */
static int outside(KitRect r)
{
    int n = 0;

    for (int32_t y = 0; y < CH; y++) {
        if (y < r.y || y >= r.y + r.h) {
            n += differing(y, 0, CW);
        } else {
            n += differing(y, 0, r.x) + differing(y, r.x + r.w, CW);
        }
    }
    return n;
}

static int draw_in(int which, KitRect area)
{
    KitObject *o = build(which);
    int n = -1;

    if (o) {
        memset(pixels, SENTINEL, sizeof pixels);
        KitCanvas c = {pixels, CW, CH, {0, 0, CW, CH}, &theme, 0};
        kit_place(o, area);
        kit_draw(o, &c);
        Print("ROWS"); for (int y = 0; y < 14; y++) { int k = 0; for (int x = 0; x < 20; x++) k += pixels[y*CW+x] != SENTINEL; Print(" %d", k); } Print("\n");
        n = outside(area);
        kit_destroy(o);
    }
    return n;
}

static void setup(void)
{
    for (int i = 0; i < KIT_ROLES; i++) {
        theme.role[i] = (uint8_t)(BASE + i);
    }
    memset(atlas, 1, sizeof atlas);
    theme.icons = atlas;
    theme.icon_count = KIT_ICONS;
}

void check_tiny_place(void)
{
    static const KitRect areas[] = {{0, 0, 8, 8}, {100, 100, 8, 8}, {5, 5, 0, 0}, {390, 290, 10, 10}};
    char bad[160] = "";
    bool seen[CLASSES] = {false};

    setup();
    for (int which = 0; which < CLASSES; which++) {
        for (int a = 0; a < 4; a++) {
            if (draw_in(which, areas[a]) != 0 && !seen[which]) {
                seen[which] = true;
                strcat(bad, names[which]);
                strcat(bad, " ");
            }
        }
    }
    report("tiny_place", bad[0] == '\0', bad);
}
