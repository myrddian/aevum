/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <stdlib.h>
#include <string.h>

#include "../../../system/drawlist/drawlist.h"
#include "../../../system/include/software_font.h"
#include "kit.h"
#include "kit_probe.h"
#include "kit_window.h"

/* Recording a canvas as draw commands. A tree of every built-in class (a toolbar with a disabled
 * button, Tabs over a Split of a Tree and an overflowing List, a row of a Button, a TextField and a
 * Label, a StatusLine, a Tooltip, and a file dialog) is drawn twice on an in-memory canvas: once
 * into pixels, and once recorded into a list over a stale page, which dl_run then runs over a stale
 * target. The two images must be equal, under the whole canvas and under an odd clip that cuts
 * glyphs and icons, and for text in more (fg, bg) pairs than there are style slots. A list too small
 * for the tree sets overflow, keeps what fitted well formed, and records nothing more, also from a
 * second canvas on the same list. */

#define W 400
#define H 304
#define STALE 0x5A
#define LIST_WORDS (64 * 1024 / 4)
#define SMALL_WORDS (2 * 1024 / 4)

typedef struct {
    KitObject *root;
    KitObject *tip;
    KitObject *dialog;
    uint8_t *drawn;  /* the pixel canvas's image */
    uint8_t *page;   /* the recording canvas's page */
    uint8_t *target; /* the list run over a stale target */
    uint32_t *words;
    bool styles; /* draw many_styles in place of the tree */
} Record;

static struct KitTheme theme;
static uint8_t atlas[KIT_ICONS * KIT_ICON_SIZE * KIT_ICON_SIZE];

/* Roles 10 to 25, and icons of many indices with transparent holes; none is KIT_CANVAS_KEY. */
static void make_theme(void)
{
    for (int i = 0; i < KIT_ROLES; i++) {
        theme.role[i] = (uint8_t)(10 + i);
    }
    for (int32_t i = 0; i < (int32_t)sizeof atlas; i++) {
        atlas[i] = i % 5 == 0 ? 0 : (uint8_t)(1 + i * 7 % 250);
    }
    theme.icons = atlas;
    theme.icon_count = KIT_ICONS;
}

static KitObject *text_of(const char *cls, const char *text)
{
    KitObject *o = kit_create(cls, 0, 0, 0);
    KitValue v = {KIT_VALUE_TEXT, 0, text};
    kit_set(o, KIT_PROP_TEXT, &v);
    return o;
}

static KitObject *files(void)
{
    KitObject *tree = kit_create("Tree", 0, 0, 0);
    KitObject *list = kit_create("List", 0, 0, 0);
    KitObject *split = kit_create("Split", 0, 0, 0);
    char text[8] = "Item 00";

    int32_t root = kit_tree_add(tree, -1, "Root", KIT_ICON_FOLDER, 0);
    for (int32_t i = 0; i < 3; i++) {
        kit_tree_add(tree, root, "Leaf", KIT_ICON_FILE, i + 1);
    }
    kit_tree_expand(tree, root, true);
    for (int32_t i = 0; i < 40; i++) {
        text[5] = (char)('0' + i / 10);
        text[6] = (char)('0' + i % 10);
        kit_list_add(list, text, KIT_ICON_FILE);
    }
    kit_split_set(split, tree, list, false, 400);
    return split;
}

static KitObject *controls(void)
{
    KitObject *row = kit_create("Stack", 0, 0, 0);
    kit_stack_add(row, text_of("Button", "Apply"), 80);
    kit_stack_add(row, text_of("TextField", "record me"), 160);
    kit_stack_add(row, text_of("Label", "Label"), 0);
    return row;
}

static KitObject *layout(void)
{
    KitObject *column = kit_create("Stack", 0, 0, 0);
    KitObject *bar = kit_create("IconBar", 0, 0, 0);
    KitObject *tabs = kit_create("Tabs", 0, 0, 0);
    KitObject *status = kit_create("StatusLine", 0, 0, 0);
    KitValue vertical = {KIT_VALUE_INT, 1, 0};

    kit_set(column, KIT_PROP_VERTICAL, &vertical);
    kit_iconbar_add(bar, KIT_ICON_NEW, 1, "New");
    kit_iconbar_add(bar, KIT_ICON_OPEN, 2, "Open");
    kit_iconbar_add(bar, KIT_ICON_SAVE, 3, "Save");
    kit_iconbar_enable(bar, 2, false);
    kit_tabs_add(tabs, "Files", files(), false);
    kit_tabs_add(tabs, "Notes", text_of("Label", "Hidden"), true);
    kit_status_text(status, "Ready");
    kit_status_field(status, 0, "Ln 1");
    kit_stack_add(column, bar, 26);
    kit_stack_add(column, tabs, 0);
    kit_stack_add(column, controls(), 24);
    kit_stack_add(column, status, 20);
    kit_place(column, (KitRect){0, 0, W, H});
    return column;
}

/* Text in 20 (fg, bg) role pairs, cycled three times: more pairs than style slots, so slots are
 * reassigned and evicted pairs come back. */
static void many_styles(KitCanvas *c)
{
    for (int32_t i = 0; i < 60; i++) {
        int32_t p = i % 20;
        uint8_t fg = (uint8_t)(p % KIT_ROLES);
        uint8_t bg = (uint8_t)(p < KIT_ROLES ? (p + 1) % KIT_ROLES : (p + 5) % KIT_ROLES);
        kit_text(c, i % 8 * 48, 40 + i / 8 * 18, "Ab", fg, bg);
    }
}

static void draw_all(Record *r, KitCanvas *c)
{
    if (r->styles) {
        many_styles(c);
        return;
    }
    kit_draw(r->root, c);
    if (r->dialog) {
        kit_draw(r->dialog, c);
    }
    kit_draw(r->tip, c);
}

static KitCanvas canvas_on(uint8_t *pixels, KitRect clip, DlList *list)
{
    KitCanvas c = {pixels, W, H, clip, &theme, 0, list, false};
    memset(pixels, STALE, (size_t)W * H);
    return c;
}

/* Draws into pixels and records into a list of capacity words; true when the list ran without
 * error and without overflow to the pixel image. */
static bool same_under(Record *r, KitRect clip, int32_t capacity, bool *overflow)
{
    DlList list = {r->words, capacity, 0};
    KitCanvas drawn = canvas_on(r->drawn, clip, NULL);
    KitCanvas recorded = canvas_on(r->page, clip, &list);
    DlTarget t = {r->target, W, H, r->page, software_font(), NULL};
    int32_t bounds[4];

    draw_all(r, &drawn);
    draw_all(r, &recorded);
    *overflow = recorded.overflow;
    memset(r->target, STALE, (size_t)W * H);
    bool ran = dl_run(&t, list.words, list.count, bounds) == 0;
    return ran && memcmp(r->drawn, r->target, (size_t)W * H) == 0;
}

/* Every canvas call, each small enough to fit had the list not overflowed. */
static void calls_after(KitCanvas *c)
{
    kit_fill(c, (KitRect){0, 0, 4, 4}, KIT_ROLE_INK);
    kit_text(c, 0, 0, "x", KIT_ROLE_INK, KIT_ROLE_FACE);
    kit_icon(c, 0, 0, KIT_ICON_NEW, false);
    kit_canvas_pixels(c, (KitRect){0, 0, 4, 4}, false);
}

/* Overflow is set once a command does not fit, what fitted is a valid list, and a later call adds
 * nothing. */
static bool split_rule(Record *r)
{
    DlList list = {r->words, SMALL_WORDS, 0};
    KitCanvas c = canvas_on(r->page, (KitRect){0, 0, W, H}, &list);
    DlTarget t = {r->target, W, H, r->page, software_font(), NULL};
    int32_t bounds[4];

    draw_all(r, &c);
    int32_t count = list.count;
    calls_after(&c);
    KitCanvas second = {r->page, W, H, {0, 0, W, H}, &theme, 0, &list, false};
    calls_after(&second);
    bool still = list.count == count;
    return c.overflow && second.overflow && still && count > 0 && count <= SMALL_WORDS &&
           dl_run(&t, list.words, count, bounds) == 0;
}

static void finish(Record *r, KitWindow *kw)
{
    kit_destroy(r->root);
    kit_destroy(r->tip);
    if (kw) {
        kit_window_close(kw);
    }
    free(r->drawn);
    free(r->page);
    free(r->target);
    free(r->words);
}

void check_record(void)
{
    Record r = {0, 0, 0, malloc((size_t)W * H), malloc((size_t)W * H), malloc((size_t)W * H),
                malloc(LIST_WORDS * sizeof(uint32_t)), false};
    KitWindow *kw = kit_window_open("Kit record", W, H, 320, 200);
    bool overflow = true;

    make_theme();
    r.root = layout();
    r.tip = text_of("Tooltip", "A tip");
    kit_place(r.tip, (KitRect){30, 22, 60, 18});
    r.dialog = kw ? kit_file_dialog(kw, "Open", "/", false, 0, 0, 0) : 0;
    bool whole = r.drawn && r.page && r.target && r.words && r.dialog;
    whole = whole && same_under(&r, (KitRect){0, 0, W, H}, LIST_WORDS, &overflow) && !overflow;
    bool odd = whole && same_under(&r, (KitRect){37, 5, 203, 241}, LIST_WORDS, &overflow) && !overflow;
    r.styles = true;
    bool styled = odd && same_under(&r, (KitRect){0, 0, W, H}, LIST_WORDS, &overflow) && !overflow;
    r.styles = false;
    report("record_identity", styled, "a recorded list ran to other than the pixel image");
    report("record_split", whole && split_rule(&r), "a full list did not set overflow, or recorded after it");
    finish(&r, kw);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
