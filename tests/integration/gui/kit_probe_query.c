/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <string.h>

#include "kit.h"
#include "kit_probe.h"

/* kit_query: the table's own answer for a class without a query entry, and the entry's whole answer
 * for a class that has one. */

static const uint32_t extra[] = {1};

static const void *probe_query(KitObject *self, const char *interface)
{
    (void)self;
    return strcmp(interface, "extra") == 0 ? extra : 0;
}

/* A measure entry would make the class a view by default, so a null view shows that query decides. */
static void probe_measure(KitObject *self, KitSize *wanted)
{
    (void)self;
    (void)wanted;
}

static const KitClassTable query_class = {
    KIT_OBJECT_V2, "QueryProbe", sizeof(KitObject), 0, 0, probe_measure, 0, 0, 0, 0, 0, probe_query};

static const KitClassTable none_class = {KIT_OBJECT_V2, "QueryNone", sizeof(KitObject), 0, 0, 0, 0, 0, 0, 0, 0, 0};

/* A class with no query entry and none of the entries that make it a view or a property holder
 * answers null for both interfaces. */
static void check_query_none(void)
{
    KitObject *n = kit_register(&none_class) ? kit_create("QueryNone", 0, 0, 0) : 0;
    bool ok = n && kit_query(n, KIT_IFACE_VIEW) == 0 && kit_query(n, KIT_IFACE_PROPS) == 0;

    report("query_none", ok, "no view or props without the entries");
    kit_destroy(n);
}

/* The selected node or item of a Tree or List. */
static int32_t selected(KitObject *o)
{
    KitValue v = {KIT_VALUE_INT, -2, 0};

    kit_get(o, KIT_PROP_SELECTED, &v);
    return v.number;
}

static void select_index(KitObject *o, int32_t index)
{
    KitValue v = {KIT_VALUE_INT, index, 0};

    kit_set(o, KIT_PROP_SELECTED, &v);
}

/* A Tree and a List under another class's table have the layout that the helpers write, so one that
 * does not check the class changes the selection: shutting the root moves it there from the child,
 * and clearing the list drops it. */
static bool helpers_refuse(KitObject *tree, KitObject *list)
{
    static KitClassTable tree_like, list_like;
    const KitClassTable *tree_class = tree->table;
    const KitClassTable *list_class = list->table;
    bool ok = kit_tree_add(tree, -1, "root", 0, 0) == 0 && kit_tree_add(tree, 0, "child", 0, 0) == 1 &&
              kit_list_add(list, "a", 0) == 0 && kit_list_add(list, "b", 0) == 1;

    kit_tree_expand(tree, 0, true);
    select_index(tree, 1);
    select_index(list, 1);
    tree_like = *tree_class;
    list_like = *list_class;
    tree->table = &tree_like;
    list->table = &list_like;
    ok = ok && selected(tree) == 1 && selected(list) == 1;
    kit_tree_expand(tree, 0, false);
    kit_list_clear(list);
    ok = ok && selected(tree) == 1 && selected(list) == 1;
    ok = ok && kit_tree_add(tree, -1, "x", 0, 0) == -1 && kit_list_add(list, "x", 0) == -1;
    tree->table = tree_class;
    list->table = list_class;
    return ok;
}

/* The helpers that take a class's object check its class first, and a null object. */
static void check_helper_class(void)
{
    KitObject *b = kit_create("Button", 0, 0, 0);
    KitObject *t = kit_create("Tree", 0, 0, 0);
    KitObject *l = kit_create("List", 0, 0, 0);
    bool ok = b && t && l && helpers_refuse(t, l) && kit_dialog_panel(b).w == 0;

    ok = ok && kit_list_add(0, "x", 0) == -1 && kit_tree_add(0, -1, "x", 0, 0) == -1 && kit_dialog_panel(0).w == 0;
    kit_list_clear(0);
    kit_tree_expand(0, 0, true);
    report("helper_wrong_class", ok, "a list, tree or dialog helper took another class's object");
    kit_destroy(l);
    kit_destroy(t);
    kit_destroy(b);
}

void check_query(void)
{
    KitObject *b = kit_create("Button", 0, 0, 0);
    KitObject *s = kit_create("Stack", 0, 0, 0);
    KitObject *q = kit_register(&query_class) ? kit_create("QueryProbe", 0, 0, 0) : 0;

    bool ok = b && s && kit_query(b, KIT_IFACE_VIEW) == b->table && kit_query(b, KIT_IFACE_PROPS) == b->table &&
              kit_query(b, "persist") == 0;
    ok = ok && kit_query(s, KIT_IFACE_VIEW) == s->table;
    report("query_default", ok, "built-in interfaces");
    ok = q && kit_query(q, "extra") == extra && kit_query(q, KIT_IFACE_VIEW) == 0;
    report("query_custom", ok, "the query entry is not the whole answer");
    ok = b && kit_query(0, KIT_IFACE_VIEW) == 0 && kit_query(b, 0) == 0;
    report("query_null", ok, "a null object or name");
    kit_destroy(q);
    kit_destroy(s);
    kit_destroy(b);
    check_query_none();
    check_helper_class();
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
