/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

#include <string.h>

/* An entry is reserved before the new task can run. This also covers
 * cancellation between task_start and the first user instruction. */
static PProcess *family[TASK_CAPACITY];
static PProcess *members[TASK_CAPACITY];
static uint32_t targets[TASK_CAPACITY];

int32_t protected_spawn(const uint32_t *a)
{
    PProcess *leader = protected_current()->space;
    Task *task;
    char name[TASK_NAME_SIZE];
    int32_t id;

    if (!a[1] || a[2] == TASK_SYSTEM || a[2] > TASK_BACKGROUND || a[0] < leader->image ||
        a[0] - leader->image >= leader->text_bytes) {
        return KERR_INVALID;
    }
    if (a[3] > (0xF0000000u - 0x40000000u) / PAGE_SIZE) {
        return KERR_NO_SPACE;
    }
    if (user_string_in(name, a[1], sizeof name) < 0) {
        return KERR_FAULT;
    }
    kernel_lock();
    id = task_prepare(&protected_thread_start, (uint32_t)&protected_thread_start, name, a[2], 0, NULL, &task);
    if (id >= 0) {
        targets[id] = a[0];
        family[id] = leader;
        leader->threads++;
        task_start(task);
    }
    kernel_unlock();
    return id;
}

PProcess *protected_parent(void)
{
    return family[sched_current()->entry->id];
}

uint32_t protected_thread_target(void)
{
    return targets[sched_current()->entry->id];
}

/* Private first leaves overlay identical virtual stack and pair bounds.
 * Copy just the slots of the shared image and arguments. Subsequent
 * mappings are published while the scheduler lock excludes other users.
 * Job, console and IPC views always remain local to their acquiring task. */
void protected_join(PProcess *p, PProcess *leader)
{
    uint32_t *to = (uint32_t *)p->root;
    uint32_t *from = (uint32_t *)leader->root;
    uint32_t *dst = (uint32_t *)p->leaf;
    uint32_t *src = (uint32_t *)leader->leaf;

    p->space = leader;
    p->image = leader->image;
    p->image_end = leader->image_end;
    p->data = leader->data;
    p->backing = leader->backing;
    p->text_bytes = leader->text_bytes;
    memcpy(dst + 16, src + 16, (PVA_PARAMS - PVA_IMAGE) / PAGE_SIZE * 4u);
    memcpy(dst + PVA_ARGS / PAGE_SIZE, src + PVA_ARGS / PAGE_SIZE, (PVA_DS_LIMIT - PVA_ARGS) / PAGE_SIZE * 4u);
    to[1] = from[1];
    memcpy(to + 4, from + 4, (192u - 4u) * 4u);
    memcpy(to + 256, from + 256, (960u - 256u) * 4u);
    members[sched_current()->entry->id] = p;
    protected_tables_changed();
}

/* A leaf above the first is shared as a whole. The low image instead
 * shares individual frames. Never publish a stack page or a borrowed view. */
void protected_publish(PProcess *leader, uint32_t va)
{
    uint32_t index = va >> 22;
    uint32_t i;

    if (!leader->threads) {
        return;
    }
    for (i = 0; i < TASK_CAPACITY; i++) {
        PProcess *p = members[i];

        if (p && family[i] == leader) {
            if (index) {
                ((uint32_t *)p->root)[index] = ((uint32_t *)leader->root)[index];
            } else {
                ((uint32_t *)p->leaf)[va >> 12] = ((uint32_t *)leader->leaf)[va >> 12];
            }
        }
    }
}

bool protected_pinned(PProcess *leader, uint32_t va)
{
    if (leader->pairs[0] == va) {
        return true;
    }
    for (uint32_t i = 0; i < TASK_CAPACITY; i++) {
        if (family[i] == leader && members[i] && members[i]->pairs[0] == va) {
            return true;
        }
    }
    return false;
}

void protected_cancel(uint32_t id)
{
    if (family[id]) {
        family[id]->threads--;
        family[id] = NULL;
        members[id] = NULL;
    }
}

/* File calls use task-owned kernel staging buffers. A deferred kill
 * exits at fs_leave before it can copy anything back into user pages. */
void protected_depart(PProcess *p)
{
    if (!p->space) {
        return;
    }
    if (p != p->space) {
        protected_unlock_all(p);
        protected_cancel(p->task->entry->id);
        return;
    }
    for (uint32_t i = 0; i < TASK_CAPACITY && p->threads; i++) {
        if (family[i] == p) {
            Task *task = task_get(i);

            if (fs_defer_kill(task)) {
                members[i]->space = NULL;
                protected_cancel(i);
            } else {
                task_release(task, -1);
            }
        }
    }
    protected_destroy(p);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
