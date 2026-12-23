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

#define TREE_MAX 64
#define LABEL_MAX 32
#define WHEEL_LINES 3
#define KEY_ENTER 40u
#define KEY_END 77u
#define KEY_HOME 74u
#define KEY_RIGHT 79u
#define KEY_LEFT 80u
#define KEY_DOWN 81u
#define KEY_UP 82u

typedef struct {
    char label[LABEL_MAX];
    int32_t parent, command;
    uint32_t icon;
    bool open;
} Node;

/* One row per visible node, depth first, in the order the nodes were added under their parent.
 * Each row is an open or shut icon (blank for a node with no children), the node's icon and its
 * label, indented 16 pixels a level. KIT_SELECTED and KIT_ACTIVATED reach the owner with the node's
 * command. KIT_PROP_SELECTED is the node's index. */
typedef struct {
    KitObject base;
    Node nodes[TREE_MAX];
    int32_t count, selected, top;
    KitClick click;
} KitTree;

typedef struct {
    int32_t node, depth;
} Row;

static void tree_init(KitObject *self)
{
    KitTree *t = (KitTree *)self;

    t->selected = -1;
    kit_click_reset(&t->click);
}

static void tree_measure(KitObject *self, KitSize *wanted)
{
    (void)self;
    wanted->w = 16 * KIT_GLYPH_W;
    wanted->h = 4 * KIT_ROW_H;
}

static int32_t walk(const KitTree *t, int32_t parent, int32_t depth, Row *rows, int32_t n)
{
    for (int32_t i = 0; i < t->count; i++) {
        if (t->nodes[i].parent == parent) {
            rows[n].node = i;
            rows[n++].depth = depth;
            if (t->nodes[i].open) {
                n = walk(t, i, depth + 1, rows, n);
            }
        }
    }
    return n;
}

static int32_t visible_rows(const KitTree *t, Row *rows)
{
    return walk(t, -1, 0, rows, 0);
}

static bool has_children(const KitTree *t, int32_t node)
{
    for (int32_t i = node + 1; i < t->count; i++) {
        if (t->nodes[i].parent == node) {
            return true;
        }
    }
    return false;
}

static int32_t rows_shown(const KitTree *t)
{
    int32_t n = t->base.area.h / KIT_ROW_H;
    return n > 0 ? n : 1;
}

static int32_t row_of(const Row *rows, int32_t n, int32_t node)
{
    for (int32_t i = 0; i < n; i++) {
        if (rows[i].node == node) {
            return i;
        }
    }
    return -1;
}

static void clamp_top(KitTree *t, int32_t n)
{
    int32_t most = n > rows_shown(t) ? n - rows_shown(t) : 0;

    t->top = t->top > most ? most : t->top;
    t->top = t->top < 0 ? 0 : t->top;
}

static void draw_row(const KitTree *t, KitCanvas *canvas, Row row, int32_t y)
{
    KitRect a = t->base.area;
    const Node *n = &t->nodes[row.node];
    bool chosen = row.node == t->selected;
    int32_t x = a.x + row.depth * KIT_ICON_SIZE;
    uint8_t back = chosen ? KIT_ROLE_SELECT : KIT_ROLE_PANE;

    kit_fill(canvas, (KitRect){a.x, y, a.w, KIT_ROW_H}, back);
    if (has_children(t, row.node)) {
        kit_icon(canvas, x, y, n->open ? KIT_ICON_TREE_OPEN : KIT_ICON_TREE_SHUT, false);
    }
    kit_icon(canvas, x + KIT_ICON_SIZE, y, n->icon, false);
    kit_text(canvas, x + 2 * KIT_ICON_SIZE + 2, y, n->label, chosen ? KIT_ROLE_SELECT_INK : KIT_ROLE_PANE_INK, back);
}

static void tree_draw(KitObject *self, KitCanvas *canvas)
{
    KitTree *t = (KitTree *)self;
    Row rows[TREE_MAX];
    int32_t n = visible_rows(t, rows);
    KitRect saved = kit_clip_enter(canvas, self->area);

    kit_fill(canvas, self->area, KIT_ROLE_PANE);
    for (int32_t i = 0; i < rows_shown(t) + 1 && t->top + i < n; i++) {
        draw_row(t, canvas, rows[t->top + i], self->area.y + i * KIT_ROW_H);
    }
    canvas->clip = saved;
}

static void reveal(KitTree *t)
{
    Row rows[TREE_MAX];
    int32_t n = visible_rows(t, rows);
    int32_t r = row_of(rows, n, t->selected);

    if (r >= 0 && r < t->top) {
        t->top = r;
    } else if (r >= t->top + rows_shown(t)) {
        t->top = r - rows_shown(t) + 1;
    }
    clamp_top(t, n);
}

static void choose(KitTree *t, int32_t node)
{
    t->selected = node;
    reveal(t);
    kit_notify_as(&t->base, KIT_SELECTED, t->nodes[node].command);
}

static bool inside_subtree(const KitTree *t, int32_t node, int32_t root)
{
    for (; node >= 0; node = t->nodes[node].parent) {
        if (node == root) {
            return true;
        }
    }
    return false;
}

void kit_tree_expand(KitObject *tree, int32_t node, bool open)
{
    KitTree *t = (KitTree *)tree;

    if (!tree || tree->table != &kit_tree_class || node < 0 || node >= t->count || !has_children(t, node)) {
        return;
    }
    t->nodes[node].open = open;
    if (!open && t->selected != node && inside_subtree(t, t->selected, node)) {
        t->selected = node;
    }
    reveal(t);
}

int32_t kit_tree_add(KitObject *tree, int32_t parent, const char *label, uint32_t icon, int32_t command)
{
    KitTree *t = (KitTree *)tree;
    Node *n;

    if (!tree || tree->table != &kit_tree_class || t->count >= TREE_MAX || parent < -1 || parent >= t->count) {
        return -1;
    }
    n = &t->nodes[t->count];
    strncpy(n->label, label ? label : "", LABEL_MAX - 1);
    n->label[LABEL_MAX - 1] = '\0';
    n->parent = parent;
    n->command = command;
    n->icon = icon;
    n->open = false;
    return t->count++;
}

static bool press(KitTree *t, const KitEvent *e)
{
    Row rows[TREE_MAX];
    int32_t n = visible_rows(t, rows);
    int32_t r = t->top + (e->y - t->base.area.y) / KIT_ROW_H;
    int32_t slot;

    if (r >= n) {
        return true;
    }
    slot = (e->x - t->base.area.x) / KIT_ICON_SIZE;
    if (slot == rows[r].depth && has_children(t, rows[r].node)) {
        kit_click_reset(&t->click);
        choose(t, rows[r].node);
        kit_tree_expand(&t->base, rows[r].node, !t->nodes[rows[r].node].open);
    } else if (kit_click_press(&t->click, rows[r].node) && rows[r].node == t->selected) {
        kit_notify_as(&t->base, KIT_ACTIVATED, t->nodes[rows[r].node].command);
    } else {
        choose(t, rows[r].node);
    }
    return true;
}

/* Moves the selection to the row delta away, or to the first or last row. */
static void move(KitTree *t, int32_t delta, bool ends)
{
    Row rows[TREE_MAX];
    int32_t n = visible_rows(t, rows);
    int32_t r = row_of(rows, n, t->selected);

    r = ends ? (delta < 0 ? 0 : n - 1) : r + delta;
    r = r < 0 ? 0 : r;
    if (n > 0 && r < n && rows[r].node != t->selected) {
        choose(t, rows[r].node);
    }
}

static bool key(KitTree *t, uint32_t code)
{
    bool has = t->selected >= 0;

    switch (code) {
    case KEY_UP:
        move(t, -1, false);
        return true;
    case KEY_DOWN:
        move(t, 1, false);
        return true;
    case KEY_HOME:
    case KEY_END:
        move(t, code == KEY_HOME ? -1 : 1, true);
        return true;
    case KEY_RIGHT:
    case KEY_LEFT:
        if (has) {
            kit_tree_expand(&t->base, t->selected, code == KEY_RIGHT);
        }
        return true;
    case KEY_ENTER:
        if (has) {
            kit_notify_as(&t->base, KIT_ACTIVATED, t->nodes[t->selected].command);
        }
        return true;
    default:
        return false;
    }
}

static bool tree_handle(KitObject *self, const KitEvent *e)
{
    KitTree *t = (KitTree *)self;
    Row rows[TREE_MAX];

    if (e->kind == KIT_EV_TIMER) {
        kit_click_tick(&t->click);
        return false;
    }
    if (e->kind == KIT_EV_WHEEL && kit_inside(self->area, e->x, e->y)) {
        t->top -= (int32_t)e->code * WHEEL_LINES;
        clamp_top(t, visible_rows(t, rows));
        return true;
    }
    if (e->kind == KIT_EV_BUTTON && e->pressed && kit_inside(self->area, e->x, e->y)) {
        return press(t, e);
    }
    return e->kind == KIT_EV_KEY && e->pressed && key(t, e->code);
}

/* The row that shows node, or nothing when it is not shown. */
static KitRect row_rect(const KitTree *t, int32_t node)
{
    Row rows[TREE_MAX];
    int32_t r = node < 0 ? -1 : row_of(rows, visible_rows(t, rows), node) - t->top;

    if (r < 0 || r >= rows_shown(t)) {
        return (KitRect){0, 0, 0, 0};
    }
    return (KitRect){t->base.area.x, t->base.area.y + r * KIT_ROW_H, t->base.area.w, KIT_ROW_H};
}

/* Which nodes are open, folded into a word: a change of it changes the rows. */
static uint32_t openings(const KitTree *t)
{
    uint32_t h = 0;

    for (int32_t i = 0; i < t->count; i++) {
        h = h * 31 + t->nodes[i].open;
    }
    return h;
}

/* What the tree consumes redraws the rows of the old and new selection when the rows stayed where
 * they were, and otherwise, after a scroll or a node opened or shut, its whole area. */
static bool tree_event(KitObject *self, const KitEvent *e)
{
    KitTree *t = (KitTree *)self;
    int32_t top = t->top;
    int32_t selected = t->selected;
    uint32_t open = openings(t);
    bool consumed = tree_handle(self, e);

    if (consumed && t->top == top && openings(t) == open) {
        kit_damage(row_rect(t, selected));
        kit_damage(row_rect(t, t->selected));
    } else if (consumed) {
        kit_damage(self->area);
    }
    return consumed;
}

static int32_t tree_get(KitObject *self, uint32_t property, KitValue *out)
{
    if (property != KIT_PROP_SELECTED) {
        return KIT_NO_PROPERTY;
    }
    out->type = KIT_VALUE_INT;
    out->number = ((KitTree *)self)->selected;
    return 0;
}

static int32_t tree_set(KitObject *self, uint32_t property, const KitValue *value)
{
    KitTree *t = (KitTree *)self;

    if (property != KIT_PROP_SELECTED) {
        return KIT_NO_PROPERTY;
    }
    t->selected = value->number >= 0 && value->number < t->count ? value->number : -1;
    reveal(t);
    return 0;
}

const KitClassTable kit_tree_class = {KIT_OBJECT_V2, "Tree", sizeof(KitTree), tree_init, 0,
                                      tree_measure,  0,      tree_draw,       tree_event, tree_get,
                                      tree_set};
