/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#include <stdlib.h>
#include <string.h>

static const KitClassTable *classes[KIT_MAX_CLASSES];
static uint32_t class_count;

/* The classes that every application has, without registering them. */
static const KitClassTable *const builtin[] = {
    &kit_stack_class,   &kit_split_class,     &kit_tabs_class,   &kit_label_class,
    &kit_button_class,  &kit_iconbar_class,   &kit_tooltip_class, &kit_scrollbar_class,
    &kit_status_class,  &kit_tree_class,      &kit_list_class,   &kit_textfield_class,
    &kit_dialog_class,  &kit_filepicker_class, &kit_table_class,  &kit_popup_class};

static const KitClassTable *find(const char *name)
{
    for (uint32_t i = 0; i < sizeof builtin / sizeof builtin[0]; i++) {
        if (strcmp(builtin[i]->name, name) == 0) {
            return builtin[i];
        }
    }
    for (uint32_t i = 0; i < class_count; i++) {
        if (strcmp(classes[i]->name, name) == 0) {
            return classes[i];
        }
    }
    return NULL;
}

bool kit_register(const KitClassTable *table)
{
    if (!table || table->version != KIT_OBJECT_V2 || !table->name || !table->name[0] ||
        table->size < sizeof(KitObject) || class_count >= KIT_MAX_CLASSES || find(table->name)) {
        return false;
    }
    classes[class_count++] = table;
    return true;
}

KitObject *kit_create(const char *class_name, KitNotify notify, void *owner, int32_t command)
{
    const KitClassTable *table = class_name ? find(class_name) : NULL;
    if (!table) {
        return NULL;
    }
    KitObject *object = malloc(table->size);
    if (!object) {
        return NULL;
    }
    memset(object, 0, table->size);
    object->table = table;
    object->notify = notify;
    object->owner = owner;
    object->command = command;
    if (table->init) {
        table->init(object);
    }
    return object;
}

void kit_destroy(KitObject *object)
{
    if (!object) {
        return;
    }
    if (object->table->destroy) {
        object->table->destroy(object);
    }
    free(object);
}

void kit_measure(KitObject *object, KitSize *wanted)
{
    wanted->w = 0;
    wanted->h = 0;
    if (object && object->table->measure) {
        object->table->measure(object, wanted);
    }
}

void kit_place(KitObject *object, KitRect area)
{
    if (!object) {
        return;
    }
    object->area = area;
    if (object->table->place) {
        object->table->place(object, area);
    }
}

/* Draws with the clip narrowed to the object's area, so that no class can paint outside it whatever
 * its area is, such as the few pixels that a resize leaves it. */
void kit_draw(KitObject *object, KitCanvas *canvas)
{
    if (!object || !object->table->draw) {
        return;
    }
    KitRect saved = canvas->clip;
    KitRect a = object->area;
    int32_t x0 = a.x > saved.x ? a.x : saved.x;
    int32_t y0 = a.y > saved.y ? a.y : saved.y;
    int32_t x1 = a.x + a.w < saved.x + saved.w ? a.x + a.w : saved.x + saved.w;
    int32_t y1 = a.y + a.h < saved.y + saved.h ? a.y + a.h : saved.y + saved.h;

    if (x1 > x0 && y1 > y0) {
        canvas->clip = (KitRect){x0, y0, x1 - x0, y1 - y0};
        object->table->draw(object, canvas);
        canvas->clip = saved;
    }
}

/* An object that consumes the event without saying what it changed (kit_damage) leaves the window
 * to redraw everything. The object may be gone once its handler returns, so nothing touches it. */
bool kit_event(KitObject *object, const KitEvent *event)
{
    if (!object || !object->table->event) {
        return false;
    }
    uint32_t claims = kit_scope_claims();
    bool consumed = object->table->event(object, event);

    if (consumed && kit_scope_claims() == claims) {
        kit_scope_unclaimed();
    }
    return consumed;
}

int32_t kit_get(KitObject *object, uint32_t property, KitValue *out)
{
    if (!object || !object->table->get) {
        return KIT_NO_PROPERTY;
    }
    return object->table->get(object, property, out);
}

int32_t kit_set(KitObject *object, uint32_t property, const KitValue *value)
{
    if (!object || !object->table->set) {
        return KIT_NO_PROPERTY;
    }
    return object->table->set(object, property, value);
}

const void *kit_query(KitObject *object, const char *interface)
{
    if (!object || !interface) {
        return NULL;
    }
    const KitClassTable *table = object->table;
    if (table->query) {
        return table->query(object, interface);
    }
    if (strcmp(interface, KIT_IFACE_VIEW) == 0) {
        return table->measure || table->place || table->draw || table->event ? table : NULL;
    }
    if (strcmp(interface, KIT_IFACE_PROPS) == 0) {
        return table->get || table->set ? table : NULL;
    }
    return NULL;
}

void kit_notify(KitObject *object, uint32_t what)
{
    if (object) {
        kit_notify_as(object, what, object->command);
    }
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
