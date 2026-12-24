/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "model.h"

/* The thread never touches the window: it reports through work, which the window's loop reads. It uses no
 * heap. A copy is made beside nothing else of its name, so that one that fails or is cancelled can be
 * taken away whole and leaves what was there. */

#define BLOCK 65536 /* each turn from one disk to another costs the kernel a read of its table */
#define ARENA 65536

Work work;

static uint8_t block[BLOCK];
static char arena[ARENA]; /* the listings of the folders the walk is in, one after the other */
static uint32_t arena_used;
static char source[PATH_MAX];
static char target[PATH_MAX];
static bool tidying; /* what remains must be done whole: a cancel, which may come at any time, is too late */

static bool cancelled(void)
{
    return work.cancel && !tidying;
}

/* Adds name to path. Returns the length to cut it back to, or -1 when it is too long. */
static int32_t step_in(char *path, const char *name, size_t length)
{
    size_t old = strlen(path);

    if (old + 1 + length >= PATH_MAX) {
        return -1;
    }
    path[old] = '/';
    memcpy(path + old + 1, name, length);
    path[old + 1 + length] = '\0';
    return (int32_t)old;
}

static int32_t copy_file(uint32_t size)
{
    uint32_t at = 0;

    do {
        int32_t whole = size ? FileReadAt(source, block, BLOCK, at) : 0;
        if (whole < 0) {
            return whole;
        }
        if ((uint32_t)whole != size) {
            return KERR_BUSY; /* another program is writing it */
        }
        uint32_t n = size - at > BLOCK ? BLOCK : size - at;
        int32_t status = at ? FileAppend(target, block, n) : FileWrite(target, block, n);
        if (status < 0) {
            return status;
        }
        at += n;
        work.bytes += n;
        if (cancelled()) {
            return WORK_CANCELLED;
        }
    } while (at < size);
    work.files++;
    return 0;
}

static int32_t copy_tree(void);
static int32_t delete_tree(char *path);

/* Does the copy (path null) or the deletion of path for every entry of the folder it is at. */
static int32_t each(char *path)
{
    uint32_t mark = arena_used;
    int32_t status = folder_list(path ? path : source, arena + arena_used, ARENA - arena_used);
    char *line = arena + arena_used;

    if (status < 0) {
        return status;
    }
    arena_used += strlen(line) + 1;
    status = 0;
    while (*line && status == 0) {
        char *end = strchr(line, '\n');
        size_t length = (size_t)(end - line);
        length -= length && end[-1] == '/' ? 1 : 0;
        if (path) {
            int32_t old = step_in(path, line, length);
            status = old < 0 ? KERR_INVALID : delete_tree(path);
            path[old < 0 ? strlen(path) : (size_t)old] = '\0';
        } else {
            int32_t from = step_in(source, line, length);
            int32_t to = from < 0 ? -1 : step_in(target, line, length);
            status = to < 0 ? KERR_INVALID : copy_tree();
            if (to >= 0) {
                target[to] = '\0';
            }
            if (from >= 0) {
                source[from] = '\0';
            }
        }
        line = end + 1;
    }
    arena_used = mark;
    return status;
}

static int32_t copy_tree(void)
{
    KFileStat stat;
    int32_t status = FileStat(source, &stat);

    if (status != 0) {
        return status;
    }
    if (cancelled()) {
        return WORK_CANCELLED;
    }
    if (!stat.is_dir) {
        return copy_file(stat.size);
    }
    status = DirMake(target);
    return status == 0 ? each(0) : status;
}

static int32_t delete_tree(char *path)
{
    KFileStat stat;
    int32_t status = FileStat(path, &stat);

    if (status == 0 && cancelled()) {
        return WORK_CANCELLED;
    }
    if (work.op == WORK_EMPTY && name_same(path_name(path), TRASH_LIST)) {
        return status; /* goes last, so that what is left still knows where it came from */
    }
    if (status == 0 && stat.is_dir) {
        status = each(path);
    }
    if (status == 0) {
        status = FileDelete(path);
        work.files += status == 0;
        if (status == KERR_INVALID && stat.is_dir) {
            status = KERR_CORRUPT; /* all it listed is gone, so it holds an entry that the kernel leaves out */
        }
    }
    return status;
}

/* Copies work.from to the free name out, and takes away what it made when it fails. */
static int32_t copy_whole(const char *out)
{
    KFileStat stat;

    if (FileStat(out, &stat) != KERR_NOT_FOUND) {
        return KERR_EXISTS; /* another program made it since the name was found free, and it is not ours to delete */
    }
    strcpy(source, work.from);
    strcpy(target, out);
    int32_t status = copy_tree();
    if (status != 0) {
        tidying = true;
        arena_used = 0;
        strcpy(target, out);
        delete_tree(target);
        tidying = false;
    }
    return status;
}

/* Puts the finished file made in the place of the one at work.to, which is kept until then. */
static int32_t put_in_place(const char *made)
{
    char folder[PATH_MAX];
    char old[PATH_MAX];

    path_parent(folder, work.to);
    if (!path_free_name(old, folder, "OLD.TMP")) {
        return KERR_INVALID;
    }
    int32_t status = FileRename(work.to, old);
    if (status != 0) {
        return status;
    }
    status = FileRename(made, work.to);
    if (status != 0) {
        FileRename(old, work.to);
        return status;
    }
    FileDelete(old);
    return 0;
}

static int32_t copy(void)
{
    char folder[PATH_MAX];
    char made[PATH_MAX];

    if (!work.replace) {
        return copy_whole(work.to);
    }
    path_parent(folder, work.to);
    if (!path_free_name(made, folder, "NEW.TMP")) {
        return KERR_INVALID;
    }
    int32_t status = copy_whole(made);
    if (status == 0) {
        status = put_in_place(made);
        if (status != 0) {
            FileDelete(made);
        }
    }
    return status;
}

/* Leaves the path's first name. */
static void cut_to_first(char *path)
{
    char *end = strchr(path + 1, '/');

    if (end) {
        *end = '\0';
    }
}

/* Whether the two paths may be on different disks: those that begin with the same name are on one. A
 * rename between disks is refused as an invalid one, and only then can a move be a copy. */
static bool other_disk(void)
{
    char a[PATH_MAX];
    char b[PATH_MAX];

    strcpy(a, work.from);
    strcpy(b, work.to);
    cut_to_first(a);
    cut_to_first(b);
    return !path_same(a, b);
}

static int32_t move(void)
{
    int32_t status = work.replace ? put_in_place(work.from) : FileRename(work.from, work.to);

    if (status != KERR_INVALID || !other_disk()) {
        return status;
    }
    status = copy();
    if (status == 0) {
        tidying = true; /* the copy is whole, so the original goes */
        strcpy(source, work.from);
        status = delete_tree(source);
    }
    return status;
}

static int32_t empty(void)
{
    char list[PATH_MAX];

    strcpy(source, path_trash);
    int32_t status = each(source);
    if (status == 0) {
        path_join(list, path_trash, TRASH_LIST);
        status = FileDelete(list);
        status = status == KERR_NOT_FOUND ? 0 : status;
    }
    return status;
}

static void run(void)
{
    int32_t status;

    arena_used = 0;
    tidying = false;
    if (work.op == WORK_COPY) {
        status = copy();
    } else if (work.op == WORK_MOVE) {
        status = move();
    } else if (work.op == WORK_EMPTY) {
        status = empty();
    } else {
        strcpy(source, work.from);
        status = delete_tree(source);
    }
    work.status = status;
    work.running = false;
    TaskExit(0);
}

int32_t work_start(void)
{
    work.bytes = 0;
    work.files = 0;
    work.cancel = false;
    work.status = 0;
    work.running = true;
    int32_t task = TaskSpawnFn(run, "FILESWORK", TASK_INTERACTIVE, 1);
    if (task < 0) {
        work.running = false;
        return task;
    }
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
