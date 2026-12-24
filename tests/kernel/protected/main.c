/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "../../../kernel/gfx_device.h"
#include "../../../kernel/protected/protected.h"

#include "ptest.h"

#include <string.h>

/* The KernelMain of build/kernel-protected-test.c32n, for the stack-v6-mmu microcode only. It boots
 * the real kernel, then runs the protected test program (ptest.c, embedded as ptest_object) three
 * times: first in the fault mode, which the kernel must end with -1 while it goes on, then in the
 * device mode, which reads the sound page without the claim and must end the same way, then in the
 * full mode, which must exit with PTEST_PASS. It checks the dispatcher's counters and halts with TOS 1
 * on success and 0 on any failure, which the compact RTL bench and the emulator both report. */

extern uint32_t heap_object_words[];
extern const uint32_t heap_object_bytes;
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

/* Runs the full program with the system console's input, as a shell gives it to the program it
 * starts, and pushes it the event it reads with GetEvent. */
static int32_t run_with_event(const char *name, const uint32_t *params)
{
    int32_t id = protected_run(ptest_object_words, ptest_object_bytes, name, params, PTEST_PARAMS);

    if (id < 0) {
        return id;
    }
    expect(TaskForeground(id) == 0 && ConPush(PTEST_CONSOLE, params[PTEST_EVENT]) == 0,
           "an event pushed for GetEvent");
    return TaskWait(id);
}

/* With PPROBE_ENABLED, the stages of the cheapest TaskId call, in edges from the user exit vector.
 * The pause lets the RTL bench, which prints the screen every million clocks, show them. */
static void report_probes(void)
{
    const uint32_t *b = pprobe_best;

    if (b[PPROBE_RESUME] == 0) {
        return;
    }
    Print("probe: vector %u serve %u call %u\n", b[PPROBE_VECTOR], b[PPROBE_SERVE], b[PPROBE_CALL]);
    Print("probe: returned %u enter %u resume %u\n", b[PPROBE_RETURNED], b[PPROBE_ENTER], b[PPROBE_RESUME]);
    TaskSleep(150);
}

static bool check_counters(void)
{
    const PStats *stats = &protected_stats;
    bool ok = expect(stats->terminated == 10, "ten tasks terminated");

    ok = expect(stats->interrupts > 0, "a user interrupt resumed") && ok;
    ok = expect(stats->unknown == 2 && stats->refused == 2, "unknown and refused counts") && ok;
    ok = expect(stats->faults >= 7, "refused pointers") && ok;
    ok = expect(stats->repaired >= 2, "stack pages mapped on first touch") && ok;
    /* Three sound accesses, and on Graphics V2 at least seven graphics ones (ptest_graphics.c). */
    ok = expect(stats->devices >= (gfx_device_v2 ? 10u : 3u), "device accesses emulated by the drivers") && ok;
    ok = expect(stats->instructions == 5, "DI, EI and three RDCTX emulated") && ok;
    Print("protected test: %u system calls, %u interrupts, %u terminated, %u unknown, "
          "%u refused, %u pointer faults, %u repaired, %u device, %u instructions\n", stats->syscalls,
          stats->interrupts, stats->terminated, stats->unknown, stats->refused, stats->faults,
          stats->repaired, stats->devices, stats->instructions);
    return ok;
}

static bool run_pairs(uint32_t *params)
{
    int32_t first;
    int32_t second;
    int32_t a;
    int32_t b;

    params[PTEST_MODE] = PTEST_PAIRS;
    kernel_lock();
    first = protected_run(ptest_object_words, ptest_object_bytes, "PAIR-A", params, PTEST_PARAMS);
    second = protected_run(ptest_object_words, ptest_object_bytes, "PAIR-B", params, PTEST_PARAMS);
    kernel_unlock();
    a = first < 0 ? first : TaskWait(first);
    b = second < 0 ? second : TaskWait(second);
    return expect(a == PTEST_PASS && b == PTEST_PASS, "independent pair heaps across yields");
}

/* Each access below gets a bus error inside the kernel's driver. It ends the program with -1, and
 * the next program can still take the screen and the sound. */
static bool run_absent(uint32_t *params)
{
    static const uint32_t addresses[] = {PTEST_GFX_ABSENT, PTEST_SOUND_ABSENT};
    bool ok = true;

    for (uint32_t i = 0; i < sizeof addresses / sizeof addresses[0]; i++) {
        params[PTEST_ADDRESS] = addresses[i];
        for (uint32_t mode = PTEST_ABSENT_STORE; mode <= PTEST_ABSENT_BYTE; mode++) {
            params[PTEST_MODE] = mode;
            ok = expect(run("PABSENT", params) == -1, "a register that does not exist ends with -1") && ok;
        }
    }
    return ok;
}

static bool run_heap(void)
{
    KMemInfo before;
    KMemInfo after;
    int32_t id;
    int32_t code;

    MemInfo(&before);
    id = protected_run(heap_object_words, heap_object_bytes, "HEAP", NULL, 0);
    code = id < 0 ? id : TaskWait(id);
    MemInfo(&after);
    Print("protected test: heap exit code %d\n", code);
    return expect(code == PTEST_PASS && before.pool_pages_used == after.pool_pages_used,
                  "libc, sparse pages and task teardown");
}

/* Two threads can fault on one absent page before either is served. The second repair then
 * finds the page mapped, and must resume the thread unless the page refuses its access. */
static bool run_shared_fault(void)
{
    static PProcess process;
    uint32_t *root = (uint32_t *)PagesTake(1);
    uint32_t *leaf = (uint32_t *)PagesTake(1);
    uint32_t va = PVA_IMAGE + 8u;
    uint32_t absent = MMU_STATUS_USER | MMU_KIND_ABSENT;
    bool ok;

    if (!root || !leaf) {
        return expect(false, "pages for the shared fault");
    }
    memset(root, 0, PAGE_SIZE);
    memset(leaf, 0, PAGE_SIZE);
    root[0] = (uint32_t)leaf | PTE_V;
    leaf[PVA_IMAGE / PAGE_SIZE] = (uint32_t)leaf | PTE_V | PTE_U | PTE_X;
    process.space = &process;
    process.root = (uint32_t)root;
    process.image = PVA_IMAGE;
    process.data = PVA_IMAGE + PAGE_SIZE;
    process.frame[PFRAME_FAULT_ADDRESS] = va;
    process.status = absent | MMU_STATUS_FETCH;
    ok = expect(protected_repair(&process), "a page another thread mapped resumes a fetch");
    process.status = absent;
    ok = expect(protected_repair(&process), "a page another thread mapped resumes a load") && ok;
    process.data = PVA_IMAGE;
    process.status = absent | MMU_STATUS_WRITE;
    ok = expect(!protected_repair(&process), "a store to a read-only page is not repaired") && ok;
    PagesFree((uint32_t)leaf, 1);
    PagesFree((uint32_t)root, 1);
    return ok;
}

void KernelMain(void)
{
    uint32_t params[PTEST_PARAMS];
    KMemInfo memory;
    int32_t code;
    bool ok = expect(protected_init() == 0, "protected_init");

    for (code = 0; code < (int32_t)kernel_export_count; code++) {
        if (kernel_exports[code].target == (const void *)&TaskId) {
            pprobe_service = (uint32_t)code;
        }
    }

    MemInfo(&memory);
    params[PTEST_FILE_SIZE] = (uint32_t)FileSize(PTEST_PATH);
    params[PTEST_POOL_PAGES] = memory.pool_pages_total;
    params[PTEST_UNKNOWN] = kernel_export_count;
    params[PTEST_SPIN] = ptest_spin(PTEST_SPIN_STEPS);
    ok = run_pairs(params) && ok;
    params[PTEST_MODE] = PTEST_FAULT;
    code = run("PFAULT", params);
    ok = expect(code == -1, "the faulting program ends with -1") && ok;
    params[PTEST_MODE] = PTEST_DEVICE;
    code = run("PDEVICE", params);
    ok = expect(code == -1, "a device access without its claim ends with -1") && ok;
    params[PTEST_MODE] = PTEST_BANK;
    ok = expect(run("PBANK", params) == -1, "direct bank START refused") && ok;
    params[PTEST_MODE] = PTEST_COMMIT;
    code = run("PCOMMIT", params);
    ok = expect(code == -1, "a store to COMMIT ends with -1") && ok;
    ok = run_absent(params) && ok;
    params[PTEST_GRAPHICS] = gfx_device_v2 ? 1u : 0u;
    params[PTEST_MODE] = PTEST_FULL;
    params[PTEST_EVENT] = (7u << 24) | 'V'; /* a character event, INPUT_EVENT_CHARACTER */
    code = run_with_event("PTEST", params);
    Print("protected test: PTEST exit code %d\n", code);
    ok = expect(code == PTEST_PASS, "the full program passes") && ok;
    ok = check_counters() && ok;
    ok = run_heap() && ok;
    ok = run_shared_fault() && ok;
    report_probes();
    Print("protected test: %s\n", ok ? "PASS" : "FAIL");
    kernel_halt(ok ? 1u : 0u);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
