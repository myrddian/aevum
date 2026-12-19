/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../../../kernel/protected/protected.h"

#include "ptest.h"

/* The KernelMain of build/kernel-protected-test.c32n, for the stack-v6-mmu microcode only. It boots
 * the real kernel, then runs the protected test program (ptest.c, embedded as ptest_object) twice:
 * first in the fault mode, which the kernel must end with -1 while it goes on, then in the full
 * mode, which must exit with PTEST_PASS. It checks the dispatcher's counters and halts with TOS 1
 * on success and 0 on any failure, which the compact RTL bench and the emulator both report. */

extern uint32_t ptest_object_words[];
extern const uint32_t ptest_object_bytes;

static bool expect(bool ok, const char *what)
{
    if (!ok) {
        Print("protected test: FAIL %s\n", what);
    }
    return ok;
}

static int32_t run(const char *name, const uint32_t *params)
{
    int32_t id = protected_run(ptest_object_words, ptest_object_bytes, name, params, PTEST_PARAMS);

    return id < 0 ? id : TaskWait(id);
}

static bool check_counters(void)
{
    const PStats *stats = &protected_stats;
    bool ok = expect(stats->terminated == 1, "one task terminated");

    ok = expect(stats->interrupts > 0, "a user interrupt resumed") && ok;
    ok = expect(stats->unknown == 2 && stats->refused == 2, "unknown and refused counts") && ok;
    ok = expect(stats->faults >= 7, "refused pointers") && ok;
    Print("protected test: %u system calls, %u interrupts, %u terminated, %u unknown, "
          "%u refused, %u pointer faults\n", stats->syscalls, stats->interrupts, stats->terminated,
          stats->unknown, stats->refused, stats->faults);
    return ok;
}

void KernelMain(void)
{
    uint32_t params[PTEST_PARAMS];
    KMemInfo memory;
    int32_t code;
    bool ok = expect(protected_init() == 0, "protected_init");

    MemInfo(&memory);
    params[PTEST_MODE] = PTEST_FAULT;
    params[PTEST_FILE_SIZE] = (uint32_t)FileSize(PTEST_PATH);
    params[PTEST_POOL_PAGES] = memory.pool_pages_total;
    params[PTEST_UNKNOWN] = kernel_export_count;
    params[PTEST_SPIN] = ptest_spin(PTEST_SPIN_STEPS);
    code = run("PFAULT", params);
    ok = expect(code == -1, "the faulting program ends with -1") && ok;
    params[PTEST_MODE] = PTEST_FULL;
    code = run("PTEST", params);
    Print("protected test: PTEST exit code %d\n", code);
    ok = expect(code == PTEST_PASS, "the full program passes") && ok;
    ok = check_counters() && ok;
    Print("protected test: %s\n", ok ? "PASS" : "FAIL");
    kernel_halt(ok ? 1u : 0u);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
