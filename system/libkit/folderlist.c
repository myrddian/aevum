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

#define LIST_FIRST 4096
#define LIST_MOST 32768

bool kit_path_join(char *out, const char *dir, const char *name)
{
    size_t d = strlen(dir);
    size_t n = strlen(name);
    bool root = d == 1 && dir[0] == '/';

    if (d + n + (root ? 0 : 1) > KIT_PATH_MAX) {
        return false;
    }
    memcpy(out, dir, d);
    if (!root) {
        out[d++] = '/';
    }
    memcpy(out + d, name, n + 1);
    return true;
}

void kit_path_parent(char *out, const char *path)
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

bool kit_is_folder(const char *path)
{
    KFileStat st;

    return path[0] && FileStat(path, &st) == 0 && st.is_dir;
}

bool kit_exists(const char *path)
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

static int32_t add_entry(KitDirEntry *out, int32_t n, int32_t max, const char *name, size_t length, bool is_dir)
{
    if (n >= max || length == 0 || length > KIT_NAME_MAX) {
        return n;
    }
    memcpy(out[n].name, name, length);
    out[n].name[length] = '\0';
    out[n].is_dir = is_dir;
    return n + 1;
}

/* One pass over the listing adds the entries that are folders or the ones that are not. */
static int32_t add_pass(KitDirEntry *out, int32_t n, int32_t max, const char *text, bool folders)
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
            n = add_entry(out, n, max, text, is_dir ? length - 1 : length, is_dir);
        }
        text = end + 1;
    }
    return n;
}

int32_t kit_dir_read(const char *folder, KitDirEntry *out, int32_t max)
{
    char *text = read_dir(folder);
    int32_t n = 0;

    if (!text) {
        return -1;
    }
    if (strcmp(folder, "/") != 0) {
        n = add_entry(out, n, max, "..", 2, true);
    }
    n = add_pass(out, n, max, text, true);
    n = add_pass(out, n, max, text, false);
    free(text);
    return n;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: LGPL-3.0-or-later
