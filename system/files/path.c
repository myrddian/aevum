/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "model.h"

#define NAME_BYTES (NAME_MAX - 1)

char path_home[PATH_MAX] = "/HOME/USER";
char path_trash[PATH_MAX] = "/HOME/USER/TRASH";

static int32_t upper(char c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : (uint8_t)c;
}

int32_t name_compare(const char *a, const char *b)
{
    while (*a && upper(*a) == upper(*b)) {
        a++;
        b++;
    }
    return upper(*a) - upper(*b);
}

bool name_same(const char *a, const char *b)
{
    return name_compare(a, b) == 0;
}

bool path_same(const char *a, const char *b)
{
    return name_same(a, b);
}

bool path_within(const char *path, const char *dir)
{
    if (strcmp(dir, "/") == 0) {
        return true;
    }
    while (*dir && upper(*path) == upper(*dir)) {
        path++;
        dir++;
    }
    return !*dir && (!*path || *path == '/');
}

bool path_join(char *out, const char *dir, const char *name)
{
    size_t length = strcmp(dir, "/") == 0 ? 0 : strlen(dir);

    if (length + 1 + strlen(name) >= PATH_MAX) {
        return false;
    }
    memmove(out, dir, length);
    out[length] = '/';
    strcpy(out + length + 1, name);
    return true;
}

void path_clean(char *path)
{
    char *out = path; /* where the next name goes, always at or before the one that is read */
    char *at = path;

    while (*at) {
        char *end = at + 1;
        while (*end && *end != '/') {
            end++;
        }
        size_t length = (size_t)(end - at);
        if (length == 3 && at[1] == '.' && at[2] == '.') {
            while (out > path && *--out != '/') {
            }
        } else if (length > 1 && !(length == 2 && at[1] == '.')) {
            memmove(out, at, length);
            out += length;
        }
        at = end;
    }
    if (out == path) {
        *out++ = '/';
    }
    *out = '\0';
}

const char *path_name(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

void path_parent(char *out, const char *path)
{
    size_t length = (size_t)(path_name(path) - path);

    length = length > 1 ? length - 1 : length;
    memmove(out, path, length);
    out[length] = '\0';
}

bool path_is_folder(const char *path)
{
    KFileStat stat;
    return FileStat(path, &stat) == 0 && stat.is_dir;
}

bool path_exists(const char *path)
{
    KFileStat stat;
    return FileStat(path, &stat) != KERR_NOT_FOUND;
}

bool name_sound(const char *name, size_t length)
{
    for (size_t i = 0; i < length; i++) {
        if (name[i] < 32 || name[i] > 126 || name[i] == '/') {
            return false;
        }
    }
    return length > 0 && length <= NAME_BYTES && !(length <= 2 && name[0] == '.' && name[length - 1] == '.');
}

bool name_valid(const char *name)
{
    size_t length = strlen(name);

    return name_sound(name, length) && name[0] != ' ' && name[length - 1] != ' ';
}

/* Appends number to out, whose length is returned. */
static size_t add_number(char *out, size_t length, int32_t number)
{
    char digits[12];
    int32_t n = 0;

    do {
        digits[n++] = (char)('0' + number % 10);
        number /= 10;
    } while (number);
    while (n) {
        out[length++] = digits[--n];
    }
    return length;
}

bool path_free_name(char *out, const char *dir, const char *name)
{
    const char *dot = strrchr(name, '.');
    size_t stem = dot && dot != name ? (size_t)(dot - name) : strlen(name);
    size_t end = strlen(name) - stem;

    if (!path_join(out, dir, name) || !path_exists(out)) {
        return path_join(out, dir, name);
    }
    for (int32_t i = 2; i < 1000; i++) {
        char next[NAME_MAX + 8];
        size_t keep = stem + 4 + end > NAME_BYTES ? NAME_BYTES - 4 - end : stem;
        if (end + 4 >= NAME_BYTES) {
            return false;
        }
        memcpy(next, name, keep);
        next[keep] = ' ';
        size_t length = add_number(next, keep + 1, i);
        strcpy(next + length, name + stem);
        if (!path_join(out, dir, next)) {
            return false;
        }
        if (!path_exists(out)) {
            return true;
        }
    }
    return false;
}

bool path_protected(const char *path)
{
    return path_within(path, "/BIN") || path_within(path, "/SYS");
}

/* A disk's own folder at the top level is where it is mounted, which no rename can move. */
static bool is_mount(const char *path)
{
    static const char *const names[] = {"/HOME", "/BOOT", "/DISK3", "/DISK4", "/DISK5",
                                        "/DISK6", "/DISK7", "/DISK8", "/DISK9"};

    for (uint32_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (path_same(path, names[i])) {
            return true;
        }
    }
    return false;
}

bool path_fixed(const char *path)
{
    char desktop[PATH_MAX];

    path_join(desktop, path_home, "DESKTOP");
    return strcmp(path, "/") == 0 || path_protected(path) || is_mount(path) || path_same(path, path_home) ||
           path_same(path, desktop) || path_same(path, path_trash);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
