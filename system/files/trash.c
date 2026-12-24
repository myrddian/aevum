/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "model.h"

/* FROM.LST has a line for each item, its name in the Trash, a tab and the path it had. A name has no tab.
 * An item with no line, as when the disk was too full for one, has no known origin and is still kept. */

#define LIST_BYTES 32768

static char list[LIST_BYTES];
static char names[LISTING_BYTES];

static void list_path(char *out)
{
    path_join(out, path_trash, TRASH_LIST);
}

static int32_t list_read(void)
{
    char path[PATH_MAX];

    list_path(path);
    int32_t size = FileRead(path, (uint8_t *)list, sizeof(list) - 1);
    size = size < 0 || size >= LIST_BYTES ? 0 : size;
    list[size] = '\0';
    return size;
}

/* The line of name in list, or null. */
static char *line_of(const char *name)
{
    size_t length = strlen(name);

    for (char *line = list; line && *line;) {
        char *tab = strchr(line, '\t');
        char *end = strchr(line, '\n');
        if (!tab || !end) {
            return 0;
        }
        if ((size_t)(tab - line) == length && memcmp(line, name, length) == 0) {
            return line;
        }
        line = end + 1;
    }
    return 0;
}

bool trash_origin(const char *name, char *out)
{
    list_read();
    char *line = line_of(name);
    if (!line) {
        return false;
    }
    char *from = strchr(line, '\t') + 1;
    size_t length = (size_t)(strchr(from, '\n') - from);
    if (length == 0 || length >= PATH_MAX) {
        return false;
    }
    memcpy(out, from, length);
    out[length] = '\0';
    if (out[0] != '/') {
        return false;
    }
    path_clean(out); /* anything can write the list, and what is protected is told by a clean path */
    return name_sound(path_name(out), strlen(path_name(out)));
}

void trash_forget(const char *name)
{
    char path[PATH_MAX];

    list_read();
    char *line = line_of(name);
    if (!line) {
        return;
    }
    char *next = strchr(line, '\n') + 1;
    memmove(line, next, strlen(next) + 1);
    list_path(path);
    if (list[0]) {
        FileWrite(path, (uint8_t *)list, strlen(list));
    } else {
        FileDelete(path);
    }
}

int32_t trash_put(const char *path)
{
    char to[PATH_MAX];
    char at[PATH_MAX];
    char line[NAME_MAX + PATH_MAX + 2];

    if (!path_is_folder(path_trash)) {
        int32_t made = DirMake(path_trash);
        if (made != 0) {
            return made;
        }
    }
    const char *name = path_name(path);
    if (!path_free_name(to, path_trash, name_same(name, TRASH_LIST) ? "FROM LST" : name)) {
        return KERR_INVALID;
    }
    int32_t status = FileRename(path, to);
    if (status != 0) {
        return status;
    }
    trash_forget(path_name(to)); /* of an item that something else took out */
    strcpy(line, path_name(to));
    strcat(line, "\t");
    strcat(line, path);
    strcat(line, "\n");
    list_path(at);
    FileAppend(at, (uint8_t *)line, strlen(line));
    return 0;
}

int32_t trash_count(void)
{
    char at[PATH_MAX];
    int32_t n = folder_list(path_trash, names, sizeof(names));

    list_path(at);
    return n > 0 ? n - path_exists(at) : 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
