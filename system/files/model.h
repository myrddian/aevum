/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#ifndef AEVUM_FILES_MODEL_H
#define AEVUM_FILES_MODEL_H

#include <aevum.h>
#include <aevum_object.h>
#include <kernel.h>
#include <stdbool.h>
#include <string.h>

/* What FILES knows of the disk: paths, the folder shown, the tree of folders, the Trash and the work
 * done on the second thread. Nothing here draws. */

#define PATH_MAX 256 /* the disk's limit of 255 bytes and the NUL */
#define NAME_MAX 41  /* 40 bytes and the NUL */
#define ENTRIES_MAX 1024
#define NODES_MAX 512
#define LISTING_BYTES (ENTRIES_MAX * 48)

/* Paths (path.c). Names compare without case, as the disk compares them. */
bool path_join(char *out, const char *dir, const char *name); /* false when it would be too long */
void path_clean(char *path); /* takes the ".", ".." and extra slashes out of an absolute path */
void path_parent(char *out, const char *path);
const char *path_name(const char *path);
bool path_same(const char *a, const char *b);
bool path_within(const char *path, const char *dir); /* also for dir itself */
bool path_is_folder(const char *path);
bool path_exists(const char *path);
bool name_same(const char *a, const char *b);
int32_t name_compare(const char *a, const char *b);
/* Whether the disk takes name: 1 to 40 printable characters without a slash, not "." or "..". */
/* Whether a name read from a disk can be added to a path. The kernel lists what is stored, so that a disk
 * made elsewhere can hold a name such as "../X", which would lead out of its folder. */
bool name_sound(const char *name, size_t length);
bool name_valid(const char *name);
/* Writes to out the first of name, "NAME 2.EXT", "NAME 3.EXT"... that dir does not have. */
bool path_free_name(char *out, const char *dir, const char *name);
/* The user's folder, and what this window does not change: the system's folders and all in them, and the
 * folders that must stay where they are. It guards against slips. The shell still changes them. */
extern char path_home[PATH_MAX];
extern char path_trash[PATH_MAX];
bool path_protected(const char *path);
bool path_fixed(const char *path);

typedef enum {
    KIND_LATER, /* not looked at yet */
    KIND_FOLDER,
    KIND_PROGRAM,
    KIND_OBJECT, /* an .OBJ file, which the desktop shows as an icon */
    KIND_CLASS,
    KIND_TEXT,
    KIND_DATA
} Kind;

typedef struct {
    char name[NAME_MAX];
    uint8_t kind;
    uint8_t class_index;
    int32_t size; /* bytes, or a folder's items, or -1 when not known */
    uint32_t stamp;
} Entry;

typedef enum { SORT_NAME, SORT_KIND, SORT_SIZE } Sort;

/* The folder shown (folder.c). order holds the entries' places as the list shows them. */
typedef struct {
    char path[PATH_MAX];
    Entry entries[ENTRIES_MAX];
    uint16_t order[ENTRIES_MAX];
    int32_t count;
    int32_t left_out; /* entries that there was no room for, or whose names are not sound */
    int32_t looked;   /* how many entries folder_look has done */
    uint32_t names;   /* a sum of the names, which tells when they changed */
    Sort sort;
    bool descending;
} Folder;

/* Reads the names of path. Returns 0 or a negative KERR, leaving the folder as it was. */
int32_t folder_read(Folder *f, const char *path);
/* Looks at the next entry for its kind and size. Returns its row when they changed, or -1. */
int32_t folder_look(Folder *f);
bool folder_changed(const Folder *f); /* whether its names are no longer those read */
void folder_sort(Folder *f);
Entry *folder_at(Folder *f, int32_t row);
int32_t folder_row(Folder *f, const char *name); /* or -1 */
void kinds_load(void);
const char *kind_name(const Entry *e);
Kind kind_of(const char *path, const char *name, uint8_t *class_index);

/* Lists the folder at path into out as DirList does. Returns the count or a negative KERR. */
int32_t folder_list(const char *path, char *out, uint32_t max);

typedef struct {
    char name[NAME_MAX];
    uint8_t depth;
    bool open;
    bool leaf;  /* it is known to hold no folder */
    bool known; /* leaf is */
} Node;

/* The folders that are open and those in them, from the top of the disk down, then the Trash (tree.c). */
typedef struct {
    Node nodes[NODES_MAX];
    int32_t count;
    int32_t trashed; /* the items in the Trash */
} Tree;

void tree_start(Tree *t);
void tree_path(const Tree *t, int32_t node, char *out);
void tree_open(Tree *t, int32_t node);
void tree_shut(Tree *t, int32_t node);
int32_t tree_show(Tree *t, const char *path); /* opens the way to path. Its node, or the nearest one's */
int32_t tree_find(const Tree *t, const char *path);
void tree_refresh(Tree *t, const char *path); /* the folders in path came or went */
int32_t tree_look(Tree *t);                   /* finds out whether one more node is a leaf: which, or -1 */
bool tree_is_trash(const Tree *t, int32_t node);

/* The Trash (trash.c): the folder path_trash, and in it a list of where each item came from. */
#define TRASH_LIST "FROM.LST"
int32_t trash_put(const char *path);
bool trash_origin(const char *name, char *out); /* false when it is not known */
void trash_forget(const char *name);
int32_t trash_count(void);

/* Copying, moving and deleting (work.c), on a thread of its own. One at a time. */
typedef enum { WORK_COPY, WORK_MOVE, WORK_DELETE, WORK_EMPTY } WorkOp;

typedef struct {
    WorkOp op;
    char from[PATH_MAX];
    char to[PATH_MAX];
    bool replace; /* to is a file that goes once the new one is whole */
    volatile uint32_t bytes, files;
    volatile bool cancel, running;
    volatile int32_t status; /* 0, or the KERR it ended with, or WORK_CANCELLED */
    bool cut;                /* what began it was a Cut, which is then used up */
} Work;

#define WORK_CANCELLED (-1000)
extern Work work;
int32_t work_start(void); /* does what work says. 0 or a negative KERR */

#endif

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
