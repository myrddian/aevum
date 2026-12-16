/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "test.h"

/* Exercise the return-address scan with three known frameless calls. A v7 C
 * caller may allocate a frame to preserve a parameter across its next call.
 * Pin the packed slots here so that compiler choices cannot change the test.
 * Each CALL +1 skips its own RET. The last function divides 1 by zero. */
static const uint32_t chain[] = {
    0x00110110u, /* CALL +1, RET */
    0x00110110u, /* CALL +1, RET */
    0x00110110u, /* CALL +1, RET */
    0x00010101u, /* LIT 1, LIT 0 */
    0x00110022u, /* DIV, RET */
};

enum { RECORD_SEQUENCE = 0, RECORD_REASON = 6, RECORD_BACKTRACE_COUNT = 18, RECORD_BACKTRACE = 19 };

static void crash_task(void)
{
    ((void (*)(void))chain)();
}

bool test_trap_frameless(void)
{
    const uint32_t *record = kernel_crash_record;
    const uint32_t *trace = &record[RECORD_BACKTRACE];
    uint32_t sequence = record[RECORD_SEQUENCE];
    int32_t id = TaskSpawnFn(&crash_task, "frameless", TASK_BACKGROUND, 1);

    CHECK(id > 0 && TaskWait(id) == -1 && record[RECORD_SEQUENCE] == sequence + 1);
    CHECK(record[RECORD_REASON] == 9 && record[RECORD_BACKTRACE_COUNT] >= 3);
    CHECK(trace[0] == (uint32_t)chain + 10u);
    CHECK(trace[1] == (uint32_t)chain + 6u);
    CHECK(trace[2] == (uint32_t)chain + 2u);
    return true;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
