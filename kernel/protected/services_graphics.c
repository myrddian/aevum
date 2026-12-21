/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../driver_request.h"
#include "../seq_internal.h"

#include <string.h>

/* The graphics calls of protected programs, the driver request entry and SymLookup (kernel ABI
 * v17, Graphics; ADR 0076). The doorbells GraphicsCommit and GraphicsUploadOpen check the claim
 * here, which their privileged callers are trusted to hold. */

#define SYMBOL_MAX 64u

static bool owns_graphics(void)
{
    return graphics_owned(sched_current());
}

static int32_t call_acquire(const uint32_t *a)
{
    (void)a;
    return GraphicsAcquire();
}

static int32_t call_owned(const uint32_t *a)
{
    (void)a;
    return GraphicsOwned();
}

static int32_t call_epoch(const uint32_t *a)
{
    (void)a;
    return (int32_t)GraphicsEpoch();
}

static int32_t call_restores(const uint32_t *a)
{
    return GraphicsRestores((int32_t)a[0]);
}

static int32_t call_wait(const uint32_t *a)
{
    return (int32_t)GraphicsWait(a[0]);
}

static int32_t call_frame(const uint32_t *a)
{
    (void)a;
    return (int32_t)WaitFrame();
}

static int32_t call_lessee(const uint32_t *a)
{
    (void)a;
    return SceneLessee();
}

static int32_t call_commit(const uint32_t *a)
{
    (void)a;
    return owns_graphics() ? (int32_t)GraphicsCommit() : KERR_REFUSED;
}

static int32_t call_upload_open(const uint32_t *a)
{
    return owns_graphics() ? (int32_t)GraphicsUploadOpen(a[0], a[1]) : KERR_REFUSED;
}

static int32_t call_request(const uint32_t *a)
{
    return DriverRequest(a[0], a[1], a[2], a[3], a[4]);
}

/* The stub address of an export a protected program may call, or 0: the stub of export i lies
 * where the kernel's own shim does, so the address is what SymLookup gives a privileged task. */
static int32_t call_sym_lookup(const uint32_t *a)
{
    char name[SYMBOL_MAX];
    int32_t length = user_string_in(name, a[0], SYMBOL_MAX);
    uint32_t i;

    if (length < 0) {
        return length;
    }
    if (length == (int32_t)SYMBOL_MAX) {
        return 0; /* longer than any export's name */
    }
    for (i = 0; i < kernel_export_count; i++) {
        if (strcmp(kernel_exports[i].name, name) == 0) {
            return protected_service(i) != NULL ? (int32_t)protected_slot_of(kernel_exports[i].target) : 0;
        }
    }
    return 0;
}

/* Return the name of a callable shim in the thread's read-only page.
 * A pointer result must never contain a kernel address or an error code. */
static int32_t call_sym_name(const uint32_t *a)
{
    uint32_t delta = a[0] - PVA_SLOTS;
    uint32_t index = delta / SHIM_SIZE;
    uint32_t offset = delta % SHIM_SIZE;
    uint32_t va = PVA_TASK_ID + sizeof(uint32_t);

    if (index >= kernel_export_count || !protected_service(index)) {
        return 0;
    }
    uint32_t pa = protected_translate(protected_current(), va, PTE_V);
    const char *name = kernel_exports[index].name;
    uint32_t size = strlen(name) + 1u;
    if (!pa || size > SYMBOL_MAX || (a[1] && user_copy_out(a[1], &offset, sizeof offset))) {
        return 0;
    }
    memcpy((void *)pa, name, size);
    return (int32_t)va;
}

const PService protected_graphics_services[] = {
    { &GraphicsAcquire, 0, false, false, &call_acquire },
    { &GraphicsOwned, 0, false, true, &call_owned },
    { &GraphicsEpoch, 0, false, true, &call_epoch },
    { &GraphicsRestores, 1, false, false, &call_restores },
    { &GraphicsWait, 1, false, false, &call_wait },
    { &WaitFrame, 0, false, false, &call_frame },
    { &SceneLessee, 0, false, true, &call_lessee },
    { &GraphicsCommit, 0, false, false, &call_commit },
    { &GraphicsUploadOpen, 2, false, true, &call_upload_open },
    { &DriverRequest, 5, false, false, &call_request },
    { &SymLookup, 1, false, false, &call_sym_lookup },
    { &SymName, 2, false, false, &call_sym_name },
};

const uint32_t protected_graphics_service_count =
    sizeof protected_graphics_services / sizeof protected_graphics_services[0];

/* Requests from a protected task copy through its tables; a privileged task's stay direct. */
static bool caller_protected(void)
{
    return protected_current() != NULL;
}

static int32_t caller_copy_in(void *dst, uint32_t va, uint32_t bytes)
{
    if (protected_current() == NULL) {
        memcpy(dst, (const void *)va, bytes);
        return 0;
    }
    return user_copy_in(dst, va, bytes);
}

static int32_t caller_copy_out(uint32_t va, const void *src, uint32_t bytes)
{
    if (protected_current() == NULL) {
        memcpy((void *)va, src, bytes);
        return 0;
    }
    return user_copy_out(va, src, bytes);
}

void protected_requests_init(void)
{
    driver_caller.is_protected = &caller_protected;
    driver_caller.copy_in = &caller_copy_in;
    driver_caller.copy_out = &caller_copy_out;
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
