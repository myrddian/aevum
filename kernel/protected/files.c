/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../fs.h"

/* The file system calls of protected programs (kernel ABI v17, Files). A path is copied in and
 * checked to fit DIR_PATH_MAX. A data buffer is staged in kernel pages, so the file system sees
 * one kernel buffer and a write commits all of its data or none: its user words are copied in
 * before the call, and a read's are copied out after it. A buffer the pool cannot stage fails
 * with KERR_NO_SPACE. */

static int32_t path_in(char *path, uint32_t va)
{
    int32_t length = user_string_in(path, va, DIR_PATH_MAX);

    if (length < 0) {
        return length;
    }
    return length == (int32_t)DIR_PATH_MAX ? KERR_INVALID : 0;
}

static uint32_t stage_pages(uint32_t bytes)
{
    return bytes / PAGE_SIZE + (bytes % PAGE_SIZE != 0 ? 1u : 0u);
}

/* The pool is the kernel's, so a stage is taken and given back under the lock. */
static uint32_t stage_take(uint32_t pages)
{
    uint32_t base;

    kernel_lock();
    base = PagesAlloc(pages);
    kernel_unlock();
    return base;
}

static void stage_free(uint32_t base, uint32_t pages)
{
    kernel_lock();
    PagesFree(base, pages);
    kernel_unlock();
}

/* Calls write, FileWrite or FileAppend, with the size user bytes at va staged in kernel pages. */
static int32_t staged_write(int32_t (*write)(const char *, uint8_t *, uint32_t), const uint32_t *a)
{
    char path[DIR_PATH_MAX];
    uint32_t pages = stage_pages(a[2]);
    uint32_t stage = 0;
    int32_t result = path_in(path, a[0]);

    if (result == 0) {
        result = user_check(a[1], a[2], false);
    }
    if (result == 0 && pages != 0) {
        stage = stage_take(pages);
        result = stage == 0 ? KERR_NO_SPACE : user_copy_in((void *)stage, a[1], a[2]);
    }
    if (result == 0) {
        result = write(path, stage != 0 ? (uint8_t *)stage : (uint8_t *)path, a[2]); /* none to stage */
    }
    if (stage != 0) {
        stage_free(stage, pages);
    }
    return result;
}

static int32_t read_whole(const char *path, uint8_t *buf, uint32_t max, uint32_t offset)
{
    (void)offset;
    return FileRead(path, buf, max);
}

static int32_t list_dir(const char *path, uint8_t *buf, uint32_t max, uint32_t offset)
{
    (void)offset;
    return DirList(path, buf, max);
}

/* The bytes a read put in its buffer: FileRead and FileReadAt return the file's size and fill
 * min(max, size - offset); DirList returns its entry count and may fill any of the max bytes, so
 * its whole buffer is staged in first and copied back, and no stale pool word reaches the user. */
static uint32_t filled(int32_t result, uint32_t max, uint32_t offset, bool listing)
{
    uint32_t size = (uint32_t)result;

    if (listing || result < 0) {
        return result < 0 ? 0 : max;
    }
    return offset >= size ? 0 : size - offset < max ? size - offset : max;
}

/* Reads into a staged buffer of up to max bytes with read, then copies what it filled out to va.
 * offset is passed to FileReadAt; DirList and FileRead ignore it. */
static int32_t staged_read(const char *path, uint32_t va, uint32_t max, uint32_t offset,
                           int32_t (*read)(const char *, uint8_t *, uint32_t, uint32_t))
{
    bool listing = read == &list_dir;
    uint32_t pages = stage_pages(max);
    uint32_t stage = 0;
    uint32_t bytes;
    int32_t result = user_check(va, max, true);

    if (result == 0 && pages != 0) {
        stage = stage_take(pages);
        result = stage == 0 ? KERR_NO_SPACE : listing ? user_copy_in((void *)stage, va, max) : 0;
    }
    if (result == 0) {
        result = read(path, stage != 0 ? (uint8_t *)stage : (uint8_t *)path, max, offset);
    }
    bytes = filled(result, max, offset, listing);
    if (bytes != 0 && user_copy_out(va, (const void *)stage, bytes) != 0) {
        result = KERR_FAULT;
    }
    if (stage != 0) {
        stage_free(stage, pages);
    }
    return result;
}

static int32_t call_file_read(const uint32_t *a)
{
    char path[DIR_PATH_MAX];
    int32_t result = path_in(path, a[0]);

    return result != 0 ? result : staged_read(path, a[1], a[2], 0, &read_whole);
}

static int32_t call_file_read_at(const uint32_t *a)
{
    char path[DIR_PATH_MAX];
    int32_t result = path_in(path, a[0]);

    return result != 0 ? result : staged_read(path, a[1], a[2], a[3], &FileReadAt);
}

static int32_t call_dir_list(const uint32_t *a)
{
    char path[DIR_PATH_MAX];
    int32_t result = path_in(path, a[0]);

    return result != 0 ? result : staged_read(path, a[1], a[2], 0, &list_dir);
}

static int32_t call_file_write(const uint32_t *a)
{
    return staged_write(&FileWrite, a);
}

static int32_t call_file_append(const uint32_t *a)
{
    return staged_write(&FileAppend, a);
}

static int32_t call_file_stat(const uint32_t *a)
{
    char path[DIR_PATH_MAX];
    KFileStat stat;
    int32_t result = path_in(path, a[0]);

    if (result == 0) {
        result = user_check(a[1], sizeof stat, true);
    }
    if (result == 0) {
        result = FileStat(path, &stat);
    }
    return result == 0 ? user_copy_out(a[1], &stat, sizeof stat) : result;
}

static int32_t call_file_rename(const uint32_t *a)
{
    char from[DIR_PATH_MAX];
    char to[DIR_PATH_MAX];
    int32_t result = path_in(from, a[0]);

    if (result == 0) {
        result = path_in(to, a[1]);
    }
    return result == 0 ? FileRename(from, to) : result;
}

/* FileDelete, DirMake and DirChange: one path. */
static int32_t call_path(int32_t (*op)(const char *), const uint32_t *a)
{
    char path[DIR_PATH_MAX];
    int32_t result = path_in(path, a[0]);

    return result == 0 ? op(path) : result;
}

static int32_t call_file_delete(const uint32_t *a)
{
    return call_path(&FileDelete, a);
}

static int32_t call_dir_make(const uint32_t *a)
{
    return call_path(&DirMake, a);
}

static int32_t call_dir_change(const uint32_t *a)
{
    return call_path(&DirChange, a);
}

/* FSCK reads one sector. DiskRead never receives a user pointer. */
static int32_t call_sector(const uint32_t *a)
{
    Sector sector;
    int32_t result = user_check(a[2], SECTOR_BYTES, true);

    if (result == 0) {
        result = DiskRead(a[0], a[1], sector.bytes);
    }
    return result ? result : user_copy_out(a[2], sector.bytes, SECTOR_BYTES);
}

const PService protected_file_services[] = {
    { &DiskRead, 3, false, false, &call_sector },
    { &FileRead, 3, false, false, &call_file_read },
    { &FileReadAt, 4, false, false, &call_file_read_at },
    { &FileWrite, 3, false, false, &call_file_write },
    { &FileAppend, 3, false, false, &call_file_append },
    { &FileDelete, 1, false, false, &call_file_delete },
    { &FileStat, 2, false, false, &call_file_stat },
    { &FileRename, 2, false, false, &call_file_rename },
    { &DirMake, 1, false, false, &call_dir_make },
    { &DirList, 3, false, false, &call_dir_list },
    { &DirChange, 1, false, false, &call_dir_change },
};

const uint32_t protected_file_service_count = sizeof protected_file_services / sizeof protected_file_services[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
