/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a
 * particular purpose. See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "test.h"

bool test_shm_ranges(void)
{
    uint32_t before = memory_pages_used();
    ProgramLock();
    int32_t locked = ShmCreate(1);
    ProgramUnlock();
    if (locked != KERR_BUSY || ShmCreate(0) != KERR_INVALID ||
        ShmCreate(SHM_MAX_BYTES + 1) != KERR_INVALID || ShmCreate(0xffffffffu) != KERR_INVALID ||
        ShmMap(0, 0, 1) || ShmClose(-1) != KERR_INVALID || sizeof(KSharedRange) != 12) {
        return false;
    }
    int32_t h = ShmCreate(PAGE_SIZE + 1);
    uint8_t *p = ShmMap(h, 0, PAGE_SIZE + 1);
    bool ok = h > 0 && p && !p[0] && !p[PAGE_SIZE] && memory_pages_used() == before + 2 &&
              ShmMap(h, PAGE_SIZE, 1) == p + PAGE_SIZE && !ShmMap(h, 0, 0) &&
              !ShmMap(h, PAGE_SIZE + 1, 1) && !ShmMap(h, PAGE_SIZE, 2) &&
              !ShmMap(h, 0xffffffffu, 2) && !ShmMap(h, 2, 0xffffffffu);
    if (p) {
        p[0] = 123;
        p[PAGE_SIZE] = 45;
    }
    ok = ShmClose(h) == 0 && ok && ShmClose(h) == KERR_INVALID;
    int32_t fresh = ShmCreate(PAGE_SIZE + 1);
    p = ShmMap(fresh, 0, PAGE_SIZE + 1);
    ok = ok && fresh != h && !ShmMap(h, 0, 1) && ShmClose(h) == KERR_INVALID && p && !p[0] &&
         !p[PAGE_SIZE];
    return ShmClose(fresh) == 0 && ok && memory_pages_used() == before;
}

bool test_shm_capacity(void)
{
    uint32_t before = memory_pages_used();
    int32_t ids[SHM_CAPACITY];
    bool ok = true;
    for (uint32_t i = 0; i < SHM_CAPACITY; i++) {
        ids[i] = ShmCreate(1);
        ok = ok && ids[i] > 0 && ShmMap(ids[i], 0, 1);
    }
    ok = ok && ShmCreate(1) == KERR_NO_SPACE;
    for (uint32_t i = 0; i < SHM_CAPACITY; i++) {
        ok = ShmClose(ids[i]) == 0 && ok;
    }
    return ok && memory_pages_used() == before;
}

static volatile bool finished;

static void clear_large_buffer(void)
{
    ShmCreate(SHM_MAX_BYTES);
    finished = true;
}

/* Clearing 2 MiB spans several time slices. Stop the creator once it holds the
 * pages but before it has published the handle. Allow one extra page for its heap. */
bool test_shm_interrupt(void)
{
    uint32_t before = memory_pages_used();
    finished = false;
    int32_t id = TaskSpawnFn(clear_large_buffer, "clear", TASK_SYSTEM, 1);
    if (id <= 0) {
        return false;
    }
    while (!finished && memory_pages_used() == before + 1) {
        TaskYield();
    }
    bool clearing = !finished && memory_pages_used() == before + 1 + SHM_MAX_BYTES / PAGE_SIZE;
    return TaskKill(id) == 0 && clearing && !finished && memory_pages_used() == before;
}

static volatile int32_t inbox;

static void creator(void)
{
    KMessage msg = {0};
    int32_t h = ShmCreate(16);
    uint32_t *p = ShmMap(h, 0, 16);
    if (!p) {
        TaskExit(1);
    }
    p[3] = 42;
    msg.type = (uint32_t)h;
    if (MsgSend(inbox, &msg, &msg) || p[3] != 43) {
        TaskExit(2);
    }
    /* Exit with the creator's holding still live. */
}

static bool handoff(bool kill)
{
    int32_t id = TaskSpawnFn(creator, "shm", TASK_SYSTEM, 0);
    KMessage msg;
    if (id <= 0 || MsgReceive(inbox, &msg, MSG_WAIT)) {
        return false;
    }
    int32_t h = (int32_t)msg.type;
    bool ok = !ShmMap(h, 15, 2) && ShmClose(h) == KERR_INVALID;
    volatile uint32_t *word = ShmMap(h, 12, 4);
    ok = ok && word && *word == 42 && ShmMap(h, 12, 4) == word;
    if (word) {
        *word = 43;
    }
    if (kill) {
        ok = TaskKill(id) == 0 && ok && MsgReply(msg.token, &msg) == KERR_INVALID;
    } else {
        ok = MsgReply(msg.token, &msg) == 0 && TaskWait(id) == 0 && ok;
    }
    ok = ok && *word == 43 && ShmMap(h, 12, 4) == word;
    return ShmClose(h) == 0 && ok && !ShmMap(h, 0, 1);
}

bool test_shm_lifetime(void)
{
    uint32_t before = memory_pages_used();
    inbox = PortCreate(NULL);
    bool ok = inbox > 0 && handoff(false) && handoff(true);
    return PortClose(inbox) == 0 && ok && memory_pages_used() == before;
}

static void post_and_exit(void)
{
    KMessage msg = {0};
    msg.type = (uint32_t)ShmCreate(1);
    TaskExit(MsgSend(inbox, &msg, NULL));
}

/* The queued bytes outlive their sender. Only a successful map keeps the run alive. */
bool test_shm_post(void)
{
    uint32_t before = memory_pages_used();
    inbox = PortCreate(NULL);
    int32_t id = TaskSpawnFn(post_and_exit, "shm", TASK_SYSTEM, 0);
    KMessage msg;
    bool ok = id > 0 && TaskWait(id) == 0 && MsgReceive(inbox, &msg, MSG_POLL) == 0 &&
              (int32_t)msg.type > 0 && !ShmMap((int32_t)msg.type, 0, 1);
    return PortClose(inbox) == 0 && ok && memory_pages_used() == before;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
