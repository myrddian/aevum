/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include <cons32.h>
#include <kernel.h>

#define PAIR_ARENA_PAGES 256u
#define OBJECT_ARENA_PAGES 32u
#define PAIR_METADATA_PAGES 14u
#define OBJECT_METADATA_PAGES 6u
#define ARGV_PAGES 1u
#define INITIAL_PAGES 16u
#define SPARSE_OWNER_EXTRA 255u

static bool wait_for_blocked(int32_t id, uint32_t attempts)
{
    KTaskInfo info;

    for (uint32_t i = 0; i < attempts; i++) {
        if (TaskInfo(id, &info) != 0) {
            return false;
        }
        if (info.state == TASK_BLOCKED) {
            return true;
        }
        TaskSleep(10);
    }
    return false;
}

int main(void)
{
    KMemInfo before;
    KMemInfo active;
    KMemInfo after;
    KTaskMem lisp;
    KTaskInfo self;
    KTaskInfo child;

    /* The shell may be preempted after starting this fixture, while it still holds
     * the fixture file in a temporary load run. Sample after it waits for us. */
    if (TaskInfo(TaskId(), &self) != 0 || !wait_for_blocked(self.parent, 20) ||
        MemInfo(&before) != 0) {
        return 1;
    }
    int32_t id = TaskRunWith("/BIN/LISP", "--seed", TASK_INTERACTIVE, 0);
    if (id < 0) {
        return 2;
    }
    if (TaskForeground(id) != 0 || !wait_for_blocked(id, 400) ||
        TaskInfo(id, &child) != 0 || MemInfo(&active) != 0) {
        TaskKill(id);
        return 3;
    }

    uint32_t arenas = PAIR_ARENA_PAGES + OBJECT_ARENA_PAGES;
    uint32_t metadata = PAIR_METADATA_PAGES + OBJECT_METADATA_PAGES;
    if (DriverRequest(DRIVER_GRAPHICS, GFX_REQUEST_PROBE, 0, 0, 0) == 1) {
        /* The owner table now reserves a byte for every virtual page.
         * Check the reservation separately from actual pool pressure. */
        uint32_t pages = INITIAL_PAGES + arenas + metadata + SPARSE_OWNER_EXTRA;
        if (TaskMem(id, &lisp) != KERR_REFUSED || child.heap_pages != pages ||
            active.pool_pages_used <= before.pool_pages_used ||
            active.pool_pages_used >= before.pool_pages_used + pages) {
            TaskKill(id);
            return 4;
        }
        cons32_puts("\nLisp reserved 288 arena pages and 275 sparse metadata pages.\n");
    } else {
        if (TaskMem(id, &lisp) != 0 ||
            active.pool_pages_used != before.pool_pages_used + lisp.code_pages + lisp.heap_pages +
                                      ARGV_PAGES + arenas + metadata ||
            active.code_pages_used != before.code_pages_used + lisp.code_pages) {
            TaskKill(id);
            return 4;
        }
        cons32_puts("\nLisp pool has 288 arena pages and 20 metadata pages.\n");
    }

    /* Keep the parent alive while Lisp exits. Pages charged to it would still be in use. */
    if (TaskWait(id) != 0 || MemInfo(&after) != 0 ||
        after.pool_pages_used != before.pool_pages_used ||
        after.code_pages_used != before.code_pages_used ||
        after.pool_largest_free_run != before.pool_largest_free_run) {
        return 5;
    }
    cons32_puts("Lisp pool returned to baseline.\n");
    return 0;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
