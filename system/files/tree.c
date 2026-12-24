/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "model.h"

/* The nodes are the tree's rows as they show, each after the folder it is in, so that a row is a node and
 * opening a folder puts its folders in after it. */

static char listing[LISTING_BYTES];

bool tree_is_trash(const Tree *t, int32_t node)
{
    return node == t->count - 1;
}

void tree_path(const Tree *t, int32_t node, char *out)
{
    int32_t way[20];
    int32_t n = 0;

    if (tree_is_trash(t, node)) {
        strcpy(out, path_trash);
        return;
    }
    for (int32_t depth = t->nodes[node].depth; depth > 0; node--) {
        if (t->nodes[node].depth == depth) {
            way[n++] = node;
            depth--;
        }
    }
    strcpy(out, "/");
    while (n) {
        path_join(out, out, t->nodes[way[--n]].name);
    }
}

/* The node after the last one that is in node. */
static int32_t end_of(const Tree *t, int32_t node)
{
    int32_t i = node + 1;

    while (i < t->count - 1 && t->nodes[i].depth > t->nodes[node].depth) {
        i++;
    }
    return i;
}

static void take_out(Tree *t, int32_t from, int32_t to)
{
    memmove(&t->nodes[from], &t->nodes[to], (size_t)(t->count - to) * sizeof(Node));
    t->count -= to - from;
}

/* Puts name in among the children of node, by name. */
static void put_in(Tree *t, int32_t node, const char *name)
{
    int32_t depth = t->nodes[node].depth + 1;
    int32_t at = node + 1;
    int32_t end = end_of(t, node);

    if (t->count == NODES_MAX) {
        return;
    }
    while (at < end && (t->nodes[at].depth != depth || name_compare(t->nodes[at].name, name) < 0)) {
        at++;
    }
    memmove(&t->nodes[at + 1], &t->nodes[at], (size_t)(t->count - at) * sizeof(Node));
    memset(&t->nodes[at], 0, sizeof(Node));
    strcpy(t->nodes[at].name, name);
    t->nodes[at].depth = (uint8_t)depth;
    t->count++;
}

/* Lists the folder of node, leaving only its folders' names, each ended by a NUL, and an empty one last.
 * Returns how many, or a negative KERR. The Trash has a row of its own. */
static int32_t folders_of(const Tree *t, int32_t node)
{
    char path[PATH_MAX];
    char inside[PATH_MAX];
    char *out = listing;
    int32_t n = 0;

    tree_path(t, node, path);
    int32_t status = folder_list(path, listing, sizeof(listing) - 1);
    if (status < 0) {
        return status;
    }
    for (char *line = listing; *line;) {
        char *end = strchr(line, '\n');
        size_t length = (size_t)(end - line);
        if (length > 1 && end[-1] == '/' && name_sound(line, length - 1)) {
            memmove(out, line, length - 1);
            out[length - 1] = '\0';
            if (!path_join(inside, path, out) || !path_same(inside, path_trash)) {
                out += length;
                n++;
            }
        }
        line = end + 1;
    }
    *out = '\0';
    return n;
}

void tree_open(Tree *t, int32_t node)
{
    if (tree_is_trash(t, node) || t->nodes[node].open) {
        return;
    }
    int32_t n = folders_of(t, node);
    if (n < 0) {
        return;
    }
    t->nodes[node].known = true;
    t->nodes[node].leaf = n == 0;
    t->nodes[node].open = n > 0;
    for (const char *name = listing; *name; name += strlen(name) + 1) {
        put_in(t, node, name);
    }
}

void tree_shut(Tree *t, int32_t node)
{
    if (node > 0 && t->nodes[node].open) {
        take_out(t, node + 1, end_of(t, node));
        t->nodes[node].open = false;
    }
}

void tree_start(Tree *t)
{
    memset(t, 0, sizeof(*t));
    strcpy(t->nodes[0].name, "Disk");
    strcpy(t->nodes[1].name, "Trash");
    t->nodes[1].leaf = true;
    t->nodes[1].known = true;
    t->count = 2;
    tree_open(t, 0);
}

/* The child of node that path goes through, or -1. */
static int32_t child_on(const Tree *t, int32_t node, const char *path)
{
    char own[PATH_MAX];
    int32_t end = end_of(t, node);

    for (int32_t i = node + 1; i < end; i++) {
        if (t->nodes[i].depth == t->nodes[node].depth + 1) {
            tree_path(t, i, own);
            if (path_within(path, own)) {
                return i;
            }
        }
    }
    return -1;
}

int32_t tree_show(Tree *t, const char *path)
{
    int32_t node = 0;
    int32_t next;
    char own[PATH_MAX];

    if (path_within(path, path_trash)) {
        return t->count - 1;
    }
    for (;;) {
        tree_path(t, node, own);
        if (path_same(own, path)) {
            return node;
        }
        tree_open(t, node);
        next = child_on(t, node, path);
        if (next < 0) {
            return node;
        }
        node = next;
    }
}

int32_t tree_find(const Tree *t, const char *path)
{
    char own[PATH_MAX];

    for (int32_t i = 0; i < t->count; i++) {
        tree_path(t, i, own);
        if (path_same(own, path)) {
            return i;
        }
    }
    return -1;
}

static bool in_listing(const char *name)
{
    for (const char *n = listing; *n; n += strlen(n) + 1) {
        if (strcmp(n, name) == 0) {
            return true;
        }
    }
    return false;
}

void tree_refresh(Tree *t, const char *path)
{
    int32_t node = tree_find(t, path);

    t->trashed = trash_count();
    if (node < 0 || tree_is_trash(t, node)) {
        return;
    }
    t->nodes[node].known = false;
    if (!t->nodes[node].open) {
        return;
    }
    int32_t n = folders_of(t, node);
    if (n < 0) {
        return;
    }
    int32_t depth = t->nodes[node].depth + 1;
    for (int32_t i = node + 1; i < end_of(t, node);) {
        if (t->nodes[i].depth == depth && !in_listing(t->nodes[i].name)) {
            take_out(t, i, end_of(t, i));
        } else {
            i++;
        }
    }
    for (const char *name = listing; *name; name += strlen(name) + 1) {
        bool there = false;
        for (int32_t i = node + 1; i < end_of(t, node) && !there; i++) {
            there = t->nodes[i].depth == depth && strcmp(t->nodes[i].name, name) == 0;
        }
        if (!there) {
            put_in(t, node, name);
        }
    }
    t->nodes[node].known = true;
    t->nodes[node].leaf = n == 0;
    t->nodes[node].open = n > 0;
}

int32_t tree_look(Tree *t)
{
    for (int32_t i = 0; i < t->count; i++) {
        if (!t->nodes[i].known) {
            int32_t n = folders_of(t, i);
            t->nodes[i].known = true;
            t->nodes[i].leaf = n <= 0;
            return i;
        }
    }
    return -1;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
