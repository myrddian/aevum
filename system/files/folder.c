/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "model.h"

/* Names are read at once and shown. The kind and the size of each need the entry or the file itself, so
 * folder_look fills them in a few at a time while the window is idle, and goes round again afterwards:
 * a file that another program wrote is so seen in its turn. */

static char listing[LISTING_BYTES];
static ObjClassInfo classes[OBJ_CLASSES_MAX];
static int32_t class_count;

int32_t folder_list(const char *path, char *out, uint32_t max)
{
    return DirList(path, (uint8_t *)out, max);
}

void kinds_load(void)
{
    class_count = obj_class_list(classes, OBJ_CLASSES_MAX);
    class_count = class_count < 0 ? 0 : class_count;
}

static uint32_t sum(const char *text)
{
    uint32_t value = 5381;

    while (*text) {
        value = value * 33 + (uint8_t)*text++;
    }
    return value;
}

static bool hidden(const Folder *f, const char *name)
{
    return name_same(name, TRASH_LIST) && path_same(f->path, path_trash);
}

int32_t folder_read(Folder *f, const char *path)
{
    int32_t status = folder_list(path, listing, sizeof(listing));
    bool same = path_same(f->path, path);

    if (status < 0) {
        return status;
    }
    f->names = sum(listing);
    if (!same) {
        strcpy(f->path, path);
    }
    f->count = 0;
    f->left_out = 0;
    f->looked = 0;
    for (char *line = listing; *line;) {
        char *end = strchr(line, '\n');
        Entry *e = &f->entries[f->count];
        *end = '\0';
        size_t length = strlen(line);
        bool folder = length > 0 && line[length - 1] == '/';
        if (folder) {
            line[--length] = '\0';
        }
        if (length == 0 || length >= NAME_MAX || hidden(f, line)) {
            line = end + 1;
            continue;
        }
        if (f->count == ENTRIES_MAX) {
            f->left_out++;
        } else {
            strcpy(e->name, line);
            e->kind = folder ? KIND_FOLDER : KIND_LATER;
            e->size = -1;
            e->stamp = 0;
            f->order[f->count] = (uint16_t)f->count;
            f->count++;
        }
        line = end + 1;
    }
    folder_sort(f);
    return 0;
}

bool folder_changed(const Folder *f)
{
    int32_t status = folder_list(f->path, listing, sizeof(listing));
    return status == KERR_NOT_FOUND || (status >= 0 && sum(listing) != f->names);
}

/* Whether the comma list files holds the suffix that name ends in. */
static bool has_suffix(const char *files, const char *name)
{
    const char *dot = strrchr(name, '.');
    size_t length = dot ? strlen(dot) : 0;

    while (dot && *files) {
        const char *comma = strchr(files, ',');
        size_t n = comma ? (size_t)(comma - files) : strlen(files);
        char suffix[16];
        if (n == length && n < sizeof(suffix)) {
            memcpy(suffix, files, n);
            suffix[n] = '\0';
            if (name_same(suffix, dot)) {
                return true;
            }
        }
        files += comma ? n + 1 : n;
    }
    return false;
}

static bool is_text(const uint8_t *data, int32_t size)
{
    for (int32_t i = 0; i < size; i++) {
        if (data[i] < 32 && data[i] != '\n' && data[i] != '\r' && data[i] != '\t' && data[i] != '\f' && data[i] != 27) {
            return false;
        }
    }
    return true;
}

Kind kind_of(const char *path, const char *name, uint8_t *class_index)
{
    static const uint8_t elf[4] = {0x7F, 'E', 'L', 'F'};
    uint8_t data[512];

    if (has_suffix(".OBJ", name)) {
        return KIND_OBJECT;
    }
    for (int32_t i = 0; i < class_count; i++) {
        if (classes[i].files[0] && has_suffix(classes[i].files, name)) {
            *class_index = (uint8_t)i;
            return KIND_CLASS;
        }
    }
    int32_t size = FileRead(path, data, sizeof(data));
    size = size > (int32_t)sizeof(data) ? (int32_t)sizeof(data) : size;
    if (size >= 4 && memcmp(data, elf, 4) == 0) {
        return KIND_PROGRAM;
    }
    return size >= 0 && is_text(data, size) ? KIND_TEXT : KIND_DATA;
}

const char *kind_name(const Entry *e)
{
    static const char *const names[] = {"", "Folder", "Program", "Desktop object", "", "Document", "Data"};

    if (e->kind != KIND_CLASS) {
        return names[e->kind];
    }
    return classes[e->class_index].label[0] ? classes[e->class_index].label : classes[e->class_index].name;
}

static bool look_at(Folder *f, Entry *e)
{
    char path[PATH_MAX];
    KFileStat stat;
    Entry before = *e;

    if (!path_join(path, f->path, e->name)) {
        return false;
    }
    if (e->kind == KIND_FOLDER) {
        e->size = folder_list(path, listing, sizeof(listing));
        return e->size != before.size;
    }
    if (FileStat(path, &stat) != 0 || (stat.stamp == e->stamp && e->kind != KIND_LATER)) {
        return false;
    }
    e->stamp = stat.stamp;
    e->size = (int32_t)stat.size;
    e->kind = (uint8_t)kind_of(path, e->name, &e->class_index);
    return e->kind != before.kind || e->size != before.size;
}

int32_t folder_look(Folder *f)
{
    if (f->count == 0) {
        return -1;
    }
    int32_t row = f->looked % f->count;
    bool changed = look_at(f, &f->entries[f->order[row]]);
    /* The first round counts up to count. Later ones go from there, so the caller can tell them apart. */
    f->looked = f->looked < f->count ? f->looked + 1 : f->count + (row + 1) % f->count;
    return changed ? row : -1;
}

/* Whether a comes before b: folders always first, and names settle what is otherwise equal. */
static bool before(const Folder *f, const Entry *a, const Entry *b)
{
    int32_t order = 0;

    if ((a->kind == KIND_FOLDER) != (b->kind == KIND_FOLDER)) {
        return a->kind == KIND_FOLDER;
    }
    if (f->sort == SORT_KIND) {
        order = name_compare(kind_name(a), kind_name(b));
    } else if (f->sort == SORT_SIZE) {
        order = a->size < b->size ? -1 : a->size > b->size;
    }
    order = order ? order : name_compare(a->name, b->name);
    return f->descending ? order > 0 : order < 0;
}

/* A shell sort: in place, and quick for a thousand names. */
void folder_sort(Folder *f)
{
    for (int32_t gap = f->count / 2; gap > 0; gap /= 2) {
        for (int32_t i = gap; i < f->count; i++) {
            uint16_t moving = f->order[i];
            int32_t j = i;
            while (j >= gap && before(f, &f->entries[moving], &f->entries[f->order[j - gap]])) {
                f->order[j] = f->order[j - gap];
                j -= gap;
            }
            f->order[j] = moving;
        }
    }
}

Entry *folder_at(Folder *f, int32_t row)
{
    return row >= 0 && row < f->count ? &f->entries[f->order[row]] : 0;
}

int32_t folder_row(Folder *f, const char *name)
{
    for (int32_t i = 0; i < f->count; i++) {
        if (name_same(f->entries[f->order[i]].name, name)) {
            return i;
        }
    }
    return -1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
