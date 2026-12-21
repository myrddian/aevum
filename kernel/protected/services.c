/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

/* The services protected programs may call (spec/abi/kernel-v16.md#services). Each entry names
 * the export it serves by its function, so the service number is the export's index in
 * exports.c and no second list of numbers exists. An export with no entry here is refused: one
 * that would hand a user pointer to a device or to the kernel unchecked, return a kernel pointer,
 * or act on another task stays refused until it has a wrapper. Every wrapper that takes a user
 * pointer copies through uaccess.c. A void export cannot report a bad pointer, so it then does
 * nothing. */

#define STRING_CHUNK 64u

static int32_t call_putc(const uint32_t *a)
{
    cons32_putc((int)a[0]);
    return 0;
}

/* Writes the string in chunks, so its length has no limit, and stops at a page it cannot read. */
static int32_t call_puts(const uint32_t *a)
{
    char chunk[STRING_CHUNK];
    uint32_t va = a[0];
    int32_t length;

    while ((length = user_string_in(chunk, va, STRING_CHUNK)) == (int32_t)STRING_CHUNK) {
        cons32_puts(chunk);
        va += STRING_CHUNK - 1u;
    }
    if (length > 0) {
        cons32_puts(chunk);
    }
    return 0;
}

static int32_t call_set_attr(const uint32_t *a)
{
    cons32_set_attr((uint8_t)a[0]);
    return 0;
}

static int32_t call_exit(const uint32_t *a)
{
    TaskExit((int32_t)a[0]);
    return 0;
}

static int32_t call_yield(const uint32_t *a)
{
    (void)a;
    TaskYield();
    return 0;
}

static int32_t call_sleep(const uint32_t *a)
{
    TaskSleep(a[0]);
    return 0;
}

/* TaskId's own body, one call shorter on the fast path. */
static int32_t call_id(const uint32_t *a)
{
    (void)a;
    return (int32_t)sched_current()->entry->id;
}

static int32_t call_time(const uint32_t *a)
{
    (void)a;
    return (int32_t)TimeMs();
}

static int32_t call_key_avail(const uint32_t *a)
{
    (void)a;
    return KeyAvail();
}

static int32_t call_event_avail(const uint32_t *a)
{
    (void)a;
    return EventAvail();
}

static int32_t call_disk_free(const uint32_t *a)
{
    (void)a;
    return (int32_t)DiskFree();
}

static int32_t call_task_info(const uint32_t *a)
{
    KTaskInfo info;
    int32_t result = user_check(a[1], sizeof info, true);

    if (result == 0) {
        kernel_lock();
        result = protected_task_info((int32_t)a[0], &info);
        kernel_unlock();
    }
    if (result == 0) {
        result = user_copy_out(a[1], &info, sizeof info);
    }
    return result;
}

static int32_t call_mem_info(const uint32_t *a)
{
    KMemInfo info;
    int32_t result = user_check(a[0], sizeof info, true);

    if (result == 0) {
        result = MemInfo(&info);
    }
    if (result == 0) {
        result = user_copy_out(a[0], &info, sizeof info);
    }
    return result;
}

static int32_t call_file_size(const uint32_t *a)
{
    char path[DIR_PATH_MAX];
    int32_t length = user_string_in(path, a[0], DIR_PATH_MAX);

    if (length < 0) {
        return length;
    }
    return length == (int32_t)DIR_PATH_MAX ? KERR_INVALID : FileSize(path);
}

static int32_t call_goto(const uint32_t *a)
{
    ConGoto((int32_t)a[0], (int32_t)a[1]);
    return 0;
}

static int32_t call_clear(const uint32_t *a)
{
    (void)a;
    ConClear();
    return 0;
}

static int32_t call_put_at(const uint32_t *a)
{
    ConPutAt((int32_t)a[0], (int32_t)a[1], (uint8_t)a[2], (uint8_t)a[3]);
    return 0;
}

/* Copies a pair of words out to the two user pointers at a, both checked first. */
static int32_t pair_out(const uint32_t *a, int32_t first, int32_t second)
{
    if ((a[0] && user_check(a[0], 4u, true)) || (a[1] && user_check(a[1], 4u, true))) {
        return KERR_FAULT;
    }
    if ((a[0] && user_copy_out(a[0], &first, 4u)) || (a[1] && user_copy_out(a[1], &second, 4u))) {
        return KERR_FAULT;
    }
    return 0;
}

static int32_t call_size(const uint32_t *a)
{
    int32_t w;
    int32_t h;

    ConSize(&w, &h);
    pair_out(a, w, h);
    return 0;
}

static int32_t call_where(const uint32_t *a)
{
    int32_t x;
    int32_t y;
    int32_t result = ConWhere(&x, &y);
    int32_t copied = pair_out(a, x, y);

    return copied != 0 ? copied : result;
}

/* Takes the sound claim, which lets the task reach the sound page through its driver (vxd_sound.c). */
static int32_t call_sound_acquire(const uint32_t *a)
{
    (void)a;
    return SoundAcquire();
}

/* Keyboard and pointer input (kernel-v17.md#input). Both block as the task, like TaskSleep. */
static int32_t call_get_char(const uint32_t *a)
{
    (void)a;
    return GetChar();
}

static int32_t call_get_event(const uint32_t *a)
{
    (void)a;
    return GetEvent();
}

/* The kernel refuses a console the task does not own, as it does for any task. */
static int32_t call_pointer(const uint32_t *a)
{
    return ConPointer((int32_t)a[0], (int32_t)a[1]);
}

static const PService services[] = {
    { &cons32_putc, 1, true, false, &call_putc },
    { &cons32_puts, 1, true, false, &call_puts },
    { &cons32_set_attr, 1, true, false, &call_set_attr },
    { &TaskExit, 1, true, false, &call_exit },
    { &TaskYield, 0, true, false, &call_yield },
    { &TaskSleep, 1, true, false, &call_sleep },
    { &TaskId, 0, false, true, &call_id },
    { &TimeMs, 0, false, true, &call_time },
    { &TaskInfo, 2, false, false, &call_task_info },
    { &FileSize, 1, false, false, &call_file_size },
    { &KeyAvail, 0, false, false, &call_key_avail },
    { &EventAvail, 0, false, false, &call_event_avail },
    { &ConGoto, 2, true, false, &call_goto },
    { &ConClear, 0, true, false, &call_clear },
    { &ConPutAt, 4, true, false, &call_put_at },
    { &ConSize, 2, true, false, &call_size },
    { &ConWhere, 2, false, false, &call_where },
    { &MemInfo, 1, false, false, &call_mem_info },
    { &DiskFree, 0, false, false, &call_disk_free },
    { &SoundAcquire, 0, false, false, &call_sound_acquire },
    { &GetChar, 0, false, false, &call_get_char },
    { &GetEvent, 0, false, false, &call_get_event },
    { &ConPointer, 2, false, false, &call_pointer },
};

/* Each export's service, NULL for a refused one, filled once by protected_services_init. It is
 * static storage, so it is NULL past the last export too. */
const PService *protected_services[PSERVICES];

void protected_services_init(void)
{
    uint32_t i;
    uint32_t j;

    for (i = 0; i < kernel_export_count && i < PSERVICES; i++) {
        protected_services[i] = NULL;
        for (j = 0; j < sizeof services / sizeof services[0]; j++) {
            if (services[j].export == kernel_exports[i].target) {
                protected_services[i] = &services[j];
            }
        }
        for (j = 0; j < protected_print_count; j++) {
            if (protected_print_services[j].export == kernel_exports[i].target) {
                protected_services[i] = &protected_print_services[j];
            }
        }
        for (j = 0; j < protected_ipc_count; j++) {
            if (protected_ipc_services[j].export == kernel_exports[i].target) {
                protected_services[i] = &protected_ipc_services[j];
            }
        }
        for (j = 0; j < protected_console_count; j++) {
            if (protected_console_services[j].export == kernel_exports[i].target) {
                protected_services[i] = &protected_console_services[j];
            }
        }
        for (j = 0; j < protected_native_count; j++) {
            if (protected_native_services[j].export == kernel_exports[i].target) {
                protected_services[i] = &protected_native_services[j];
            }
        }
        for (j = 0; j < protected_launch_count; j++) {
            if (protected_launch_services[j].export == kernel_exports[i].target) {
                protected_services[i] = &protected_launch_services[j];
            }
        }
        for (j = 0; j < protected_memory_count; j++) {
            if (protected_memory_services[j].export == kernel_exports[i].target) {
                protected_services[i] = &protected_memory_services[j];
            }
        }
        for (j = 0; j < protected_seq_count; j++) {
            if (protected_seq_services[j].export == kernel_exports[i].target) {
                protected_services[i] = &protected_seq_services[j];
            }
        }
        for (j = 0; j < protected_file_service_count; j++) {
            if (protected_file_services[j].export == kernel_exports[i].target) {
                protected_services[i] = &protected_file_services[j];
            }
        }
        for (j = 0; j < protected_graphics_service_count; j++) {
            if (protected_graphics_services[j].export == kernel_exports[i].target) {
                protected_services[i] = &protected_graphics_services[j];
            }
        }
    }
}

/* The service of export number, or NULL when protected programs may not call it. */
const PService *protected_service(uint32_t number)
{
    return number < kernel_export_count && number < PSERVICES ? protected_services[number] : NULL;
}

/* The error result of a system call of number that names no service, or KERR_INVALID for one
 * whose service takes another number of argument words. */
int32_t protected_service_error(uint32_t number)
{
    if (number < PSERVICES && protected_services[number] != NULL) {
        return KERR_INVALID;
    }
    if (number < kernel_export_count) {
        protected_stats.refused++;
        return KERR_REFUSED;
    }
    protected_stats.unknown++;
    return KERR_NO_SERVICE;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
