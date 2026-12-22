/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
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

/* The helpers that take a class's object check its class first. A Button, or a null object, passed
 * to them must come back unchanged. */
static void check_helper_class(void)
{
    KitObject *b = kit_create("Button", 0, 0, 0);
    unsigned char before[128];
    bool sized = b && b->table->size <= sizeof before;
    bool ok;

    if (sized) {
        memcpy(before, b, b->table->size);
    }
    ok = kit_list_add(b, "x", 0) == -1 && kit_tree_add(b, -1, "x", 0, 0) == -1 && kit_dialog_panel(b).w == 0;
    kit_list_clear(b);
    kit_tree_expand(b, 0, true);
    ok = ok && kit_list_add(0, "x", 0) == -1 && kit_tree_add(0, -1, "x", 0, 0) == -1 && kit_dialog_panel(0).w == 0;
    kit_list_clear(0);
    kit_tree_expand(0, 0, true);
    ok = ok && sized && memcmp(before, b, b->table->size) == 0;
    report("helper_wrong_class", ok, "a Button changed by a list, tree or dialog helper");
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
