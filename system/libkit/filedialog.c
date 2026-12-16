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

#define FIELD_H 24
#define FIELD_GAP 4
#define KEY_ENTER 40u
#define KEY_DOWN 81u
#define KEY_UP 82u

/* The body of the file dialog: a path field over a List of the folder's entries. List item i is
 * entries[i]. dir is the folder listed, or empty when the path names none. The path field is what
 * the dialog delivers, and valid says whether the dialog may take it. */
typedef struct {
    KitObject base;
    KitObject *field;
    KitObject *list;
    char dir[KIT_PATH_MAX + 1];
    KitDirEntry entries[KIT_ENTRY_MAX];
    int32_t count;
    bool valid;
    bool list_focus; /* Enter goes to the list, after Up or Down or a click on it */
} Picker;

static void field_changed(KitObject *field, uint32_t what, int32_t command, void *owner);
static void list_changed(KitObject *list, uint32_t what, int32_t command, void *owner);

static void picker_init(KitObject *self)
{
    Picker *p = (Picker *)self;

    p->field = kit_create("TextField", field_changed, p, 0);
    p->list = kit_create("List", list_changed, p, 0);
}

static void picker_destroy(KitObject *self)
{
    kit_destroy(((Picker *)self)->field);
    kit_destroy(((Picker *)self)->list);
}

static void clear(Picker *p)
{
    p->count = 0;
    p->dir[0] = '\0';
    kit_list_clear(p->list);
}

/* Lists folder: the entries from kit_dir_read, which leads with ".." except at the top. */
static void list_folder(Picker *p, const char *folder)
{
    int32_t n = kit_dir_read(folder, p->entries, KIT_ENTRY_MAX);

    clear(p);
    if (n < 0) {
        return;
    }
    strcpy(p->dir, folder);
    for (p->count = 0; p->count < n; p->count++) {
        KitDirEntry *e = &p->entries[p->count];

        kit_list_add(p->list, e->name, e->is_dir ? KIT_ICON_FOLDER : KIT_ICON_FILE);
    }
}

static const char *field_text(Picker *p)
{
    KitValue v = {0, 0, 0};

    kit_get(p->field, KIT_PROP_TEXT, &v);
    return v.text ? v.text : "";
}

static void select_named(Picker *p, const char *path)
{
    char full[KIT_PATH_MAX + 1];
    KitValue v = {KIT_VALUE_INT, -1, 0};

    for (int32_t i = 0; i < p->count; i++) {
        if (strcmp(p->entries[i].name, "..") != 0 && kit_path_join(full, p->dir, p->entries[i].name) &&
            strcmp(full, path) == 0) {
            v.number = i;
        }
    }
    kit_set(p->list, KIT_PROP_SELECTED, &v);
}

/* Shows what the path in the field names: a folder lists itself, a file the folder that holds it
 * with the file selected, and a new name in a save dialog the folder it would go in. Anything else
 * lists nothing. Then works out whether OK may take the path. */
static void show(Picker *p)
{
    char path[KIT_PATH_MAX + 1];
    char up[KIT_PATH_MAX + 1];
    bool save = p->base.flags != 0;

    strcpy(path, field_text(p));
    kit_path_parent(up, path);
    if (kit_is_folder(path)) {
        list_folder(p, path);
    } else if (kit_exists(path)) {
        list_folder(p, up);
        select_named(p, path);
    } else if (save && path[0] && path[strlen(path) - 1] != '/' && kit_is_folder(up)) {
        list_folder(p, up);
    } else {
        clear(p);
    }
    p->valid = kit_exists(path) || (save && p->dir[0] && path[strlen(path) - 1] != '/');
}

static void set_field(Picker *p, const char *path)
{
    KitValue v = {KIT_VALUE_TEXT, 0, path};

    kit_set(p->field, KIT_PROP_TEXT, &v);
}

/* The full path of entry i, ".." being the folder above. Returns false if it is too long. */
static bool entry_path(Picker *p, int32_t i, char *out)
{
    if (strcmp(p->entries[i].name, "..") == 0) {
        kit_path_parent(out, p->dir);
        return true;
    }
    return kit_path_join(out, p->dir, p->entries[i].name);
}

static void field_changed(KitObject *field, uint32_t what, int32_t command, void *owner)
{
    Picker *p = owner;

    (void)field;
    (void)command;
    if (what == KIT_CHANGED) {
        p->list_focus = false;
        show(p);
    } else if (what == KIT_ACTIVATED && p->valid) {
        kit_notify(&p->base, KIT_ACTIVATED);
    }
}

static void list_changed(KitObject *list, uint32_t what, int32_t command, void *owner)
{
    Picker *p = owner;
    char path[KIT_PATH_MAX + 1];

    (void)list;
    if (command < 0 || command >= p->count || !entry_path(p, command, path)) {
        return;
    }
    p->list_focus = true;
    if (what == KIT_SELECTED) {
        set_field(p, path);
        p->valid = true;
    } else if (what == KIT_ACTIVATED && p->entries[command].is_dir) {
        set_field(p, path);
        show(p);
    } else if (what == KIT_ACTIVATED) {
        set_field(p, path);
        p->valid = true;
        kit_notify(&p->base, KIT_ACTIVATED);
    }
}

static void picker_measure(KitObject *self, KitSize *wanted)
{
    (void)self;
    wanted->w = 40 * KIT_GLYPH_W;
    wanted->h = FIELD_H + FIELD_GAP + 10 * KIT_ROW_H;
}

static void picker_place(KitObject *self, KitRect area)
{
    Picker *p = (Picker *)self;
    int32_t top = FIELD_H + FIELD_GAP;

    kit_place(p->field, (KitRect){area.x, area.y, area.w, FIELD_H});
    kit_place(p->list, (KitRect){area.x, area.y + top, area.w, area.h > top ? area.h - top : 0});
}

static void picker_draw(KitObject *self, KitCanvas *canvas)
{
    Picker *p = (Picker *)self;

    kit_draw_child(p->field, canvas);
    kit_draw_child(p->list, canvas);
}

static bool picker_key(Picker *p, const KitEvent *e)
{
    if (!e->pressed) {
        return false;
    }
    if (e->code == KEY_UP || e->code == KEY_DOWN) {
        p->list_focus = true;
        return kit_event(p->list, e);
    }
    return kit_event(p->list_focus && e->code == KEY_ENTER ? p->list : p->field, e);
}

static bool picker_event(KitObject *self, const KitEvent *e)
{
    Picker *p = (Picker *)self;

    switch (e->kind) {
    case KIT_EV_KEY:
        return picker_key(p, e);
    case KIT_EV_CHAR:
        p->list_focus = false;
        return kit_event(p->field, e);
    case KIT_EV_TIMER:
        return kit_event(p->list, e);
    case KIT_EV_BUTTON:
        if (e->pressed) {
            p->list_focus = !kit_inside(p->field->area, e->x, e->y);
        }
        return (kit_event(p->field, e) | kit_event(p->list, e)) != 0;
    case KIT_EV_MOTION:
    case KIT_EV_WHEEL:
        return (kit_event(p->field, e) | kit_event(p->list, e)) != 0;
    default:
        return false;
    }
}

static int32_t picker_get(KitObject *self, uint32_t property, KitValue *out)
{
    Picker *p = (Picker *)self;

    if (property == KIT_PROP_ENABLED) {
        out->type = KIT_VALUE_INT;
        out->number = p->valid;
        return 0;
    }
    return kit_get(p->field, property, out);
}

static int32_t picker_set(KitObject *self, uint32_t property, const KitValue *value)
{
    Picker *p = (Picker *)self;

    if (property != KIT_PROP_TEXT) {
        return KIT_NO_PROPERTY;
    }
    set_field(p, value->text);
    show(p);
    return 0;
}

const KitClassTable kit_filepicker_class = {KIT_OBJECT_V1, "FilePicker",  sizeof(Picker), picker_init,
                                            picker_destroy, picker_measure, picker_place,   picker_draw,
                                            picker_event,   picker_get,     picker_set};

/* The picker taking its text asks the dialog around it to close. */
static void picker_done(KitObject *picker, uint32_t what, int32_t command, void *owner)
{
    (void)picker;
    (void)command;
    if (what == KIT_ACTIVATED) {
        kit_dialog_accept(owner);
    }
}

KitObject *kit_file_dialog(KitWindow *kw, const char *title, const char *start_path, bool save, KitNotify notify,
                           void *owner, int32_t command)
{
    KitObject *body = kit_create("FilePicker", NULL, NULL, 0);
    KitValue v = {KIT_VALUE_TEXT, 0, start_path && start_path[0] ? start_path : "/"};
    KitObject *dialog;

    if (!body) {
        return NULL;
    }
    body->flags = save ? 1 : 0;
    kit_set(body, KIT_PROP_TEXT, &v);
    dialog = kit_dialog_open(kw, title, body, save ? "Save" : "Open", "Cancel");
    if (!dialog) {
        return NULL;
    }
    body->notify = picker_done;
    body->owner = dialog;
    dialog->notify = notify;
    dialog->owner = owner;
    dialog->command = command;
    return dialog;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
