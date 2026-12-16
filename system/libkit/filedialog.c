// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU Lesser General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See COPYING.LESSER and LICENSE for the terms governing use, modification, and
 * redistribution.
 */

#include "kit_internal.h"

#include <stdlib.h>
#include <string.h>

#define PATH_MAX_LEN 127
#define NAME_MAX_LEN 63
#define ENTRY_MAX 128
#define FIELD_H 24
#define FIELD_GAP 4
#define LIST_FIRST 4096
#define LIST_MOST 32768
#define KEY_ENTER 40u
#define KEY_DOWN 81u
#define KEY_UP 82u

typedef struct {
    char name[NAME_MAX_LEN + 1];
    bool is_dir;
} Entry;

/* The body of the file dialog: a path field over a List of the folder's entries. List item i is
 * entries[i]. dir is the folder listed, or empty when the path names none. The path field is what
 * the dialog delivers, and valid says whether the dialog may take it. */
typedef struct {
    KitObject base;
    KitObject *field;
    KitObject *list;
    char dir[PATH_MAX_LEN + 1];
    Entry entries[ENTRY_MAX];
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

/* Writes dir and name as one path. Returns false when it would pass 127 bytes. */
static bool join(char *out, const char *dir, const char *name)
{
    size_t d = strlen(dir);
    size_t n = strlen(name);
    bool root = d == 1 && dir[0] == '/';

    if (d + n + (root ? 0 : 1) > PATH_MAX_LEN) {
        return false;
    }
    memcpy(out, dir, d);
    if (!root) {
        out[d++] = '/';
    }
    memcpy(out + d, name, n + 1);
    return true;
}

/* The folder that holds path: "/" for a top level name. */
static void parent_of(char *out, const char *path)
{
    size_t n = strlen(path);

    while (n > 1 && path[n - 1] == '/') {
        n--;
    }
    while (n > 1 && path[n - 1] != '/') {
        n--;
    }
    while (n > 1 && path[n - 1] == '/') {
        n--;
    }
    memcpy(out, path, n);
    out[n] = '\0';
    if (n == 0) {
        strcpy(out, "/");
    }
}

static bool is_folder(const char *path)
{
    KFileStat st;

    return path[0] && FileStat(path, &st) == 0 && st.is_dir;
}

static bool exists(const char *path)
{
    KFileStat st;

    return path[0] && FileStat(path, &st) == 0;
}

/* Lists a folder into a heap buffer that the caller frees; a listing that does not fit is tried in
 * a buffer twice the size. Returns null when the folder cannot be listed. */
static char *read_dir(const char *path)
{
    for (uint32_t size = LIST_FIRST; size <= LIST_MOST; size *= 2) {
        char *buf = malloc(size);
        int32_t got;

        if (!buf) {
            return NULL;
        }
        got = DirList(path, (uint8_t *)buf, size);
        if (got >= 0) {
            return buf;
        }
        free(buf);
        if (got != KERR_NO_SPACE) {
            return NULL;
        }
    }
    return NULL;
}

static void add_entry(Picker *p, const char *name, size_t length, bool is_dir)
{
    Entry *e = &p->entries[p->count];

    if (p->count >= ENTRY_MAX || length == 0 || length > NAME_MAX_LEN) {
        return;
    }
    memcpy(e->name, name, length);
    e->name[length] = '\0';
    e->is_dir = is_dir;
    kit_list_add(p->list, e->name, is_dir ? KIT_ICON_FOLDER : KIT_ICON_FILE);
    p->count++;
}

/* One pass over the listing adds the entries that are folders or the ones that are not. */
static void add_pass(Picker *p, const char *text, bool folders)
{
    while (*text) {
        const char *end = strchr(text, '\n');
        size_t length;
        bool is_dir;

        if (!end) {
            break;
        }
        length = (size_t)(end - text);
        is_dir = length > 0 && end[-1] == '/';
        if (is_dir == folders) {
            add_entry(p, text, is_dir ? length - 1 : length, is_dir);
        }
        text = end + 1;
    }
}

static void clear(Picker *p)
{
    p->count = 0;
    p->dir[0] = '\0';
    kit_list_clear(p->list);
}

/* Lists folder, ".." first except at the top. */
static void list_folder(Picker *p, const char *folder)
{
    char *text = read_dir(folder);

    clear(p);
    if (!text) {
        return;
    }
    strcpy(p->dir, folder);
    if (strcmp(folder, "/") != 0) {
        add_entry(p, "..", 2, true);
    }
    add_pass(p, text, true);
    add_pass(p, text, false);
    free(text);
}

static const char *field_text(Picker *p)
{
    KitValue v = {0, 0, 0};

    kit_get(p->field, KIT_PROP_TEXT, &v);
    return v.text ? v.text : "";
}

static void select_named(Picker *p, const char *path)
{
    char full[PATH_MAX_LEN + 1];
    KitValue v = {KIT_VALUE_INT, -1, 0};

    for (int32_t i = 0; i < p->count; i++) {
        if (strcmp(p->entries[i].name, "..") != 0 && join(full, p->dir, p->entries[i].name) &&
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
    char path[PATH_MAX_LEN + 1];
    char up[PATH_MAX_LEN + 1];
    bool save = p->base.flags != 0;

    strcpy(path, field_text(p));
    parent_of(up, path);
    if (is_folder(path)) {
        list_folder(p, path);
    } else if (exists(path)) {
        list_folder(p, up);
        select_named(p, path);
    } else if (save && path[0] && path[strlen(path) - 1] != '/' && is_folder(up)) {
        list_folder(p, up);
    } else {
        clear(p);
    }
    p->valid = exists(path) || (save && p->dir[0] && path[strlen(path) - 1] != '/');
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
        parent_of(out, p->dir);
        return true;
    }
    return join(out, p->dir, p->entries[i].name);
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
    char path[PATH_MAX_LEN + 1];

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
