/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"

#include <string.h>

/* Native modules are emitted into private writable pages. The first
 * fetch seals a page for execution until PagesGive. Never make an
 * ordinary heap reservation executable, even on a permission fault. */
static int32_t code_locked(const uint32_t *a)
{
    PProcess *process = protected_current();
    uint32_t base = (a[0] & PAGES_FOR_PAIRS) ? 0 : protected_reserve(process, a[0]);

    if (base) {
        for (uint32_t i = 1; i < process->space->count; i++) {
            if (process->space->runs[i].base == base) {
                process->space->runs[i].code = true;
                break;
            }
        }
    }
    return base;
}

static int32_t code(const uint32_t *a)
{
    int32_t result;

    kernel_lock();
    result = code_locked(a);
    kernel_unlock();
    return result;
}

bool protected_seal_locked(PProcess *process)
{
    uint32_t va = process->frame[PFRAME_FAULT_ADDRESS];

    if (process->status != (MMU_STATUS_USER | MMU_STATUS_FETCH | 3u)) {
        return false;
    }
    for (uint32_t i = 1; i < process->space->count; i++) {
        PRun *run = &process->space->runs[i];

        if (run->code && va >= run->base && va < run->end) {
            uint32_t dir = ((uint32_t *)process->root)[va >> 22];
            uint32_t *leaf = (uint32_t *)(dir & PTE_FRAME);
            uint32_t index = (va >> 12) & 1023u;

            if (!dir || !(leaf[index] & PTE_W)) {
                return false;
            }
            leaf[index] = (leaf[index] & ~PTE_W) | PTE_X;
            protected_tables_changed();
            return true;
        }
    }
    return false;
}

bool protected_seal(PProcess *process)
{
    bool result;

    kernel_lock();
    result = protected_seal_locked(process);
    kernel_unlock();
    return result;
}

/* Lisp owns the free list. As on physical tasks HP is the end of the
 * managed arena. Pin its reservation until the matching unbind. */
static int32_t configure_locked(const uint32_t *a)
{
    PProcess *process = protected_current();

    if (!a[0]) {
        if (process->pairs[0] == PVA_PAIRS) {
            return 0;
        }
        process->pairs[0] = PVA_PAIRS;
        process->pairs[1] = process->saved_hp;
        process->pairs[2] = PVA_PAIRS + PAGE_SIZE;
        return 0;
    }
    if (process->pairs[0] != PVA_PAIRS && process->pairs[0] != a[0]) {
        return KERR_BUSY;
    }
    for (uint32_t i = 1; i < process->space->count; i++) {
        PRun *run = &process->space->runs[i];

        if (run->base == a[0] && !run->code && run->end <= RAM_END) {
            if (process->pairs[0] == PVA_PAIRS) {
                process->saved_hp = process->pairs[1];
            }
            process->pairs[0] = run->base;
            process->pairs[1] = run->end;
            process->pairs[2] = run->end;
            return 0;
        }
    }
    return KERR_INVALID;
}

static int32_t configure(const uint32_t *a)
{
    int32_t result;

    kernel_lock();
    result = configure_locked(a);
    kernel_unlock();
    return result;
}

/* The supervisor's own trap state is never armed for a user recovery. */
static int32_t guard(const uint32_t *a)
{
    PProcess *p = protected_current();
    KTrapGuard copy;

    if (!a[0]) {
        p->guard.recovery_entry = 0;
        return 0;
    }
    if ((a[0] & 3u) || user_copy_in(&copy, a[0], sizeof copy)) {
        return KERR_FAULT;
    }
    if (!copy.reason_mask || (copy.reason_mask & ~0x2E0u) ||
        !trap_text_starts(p->backing, p->text_bytes, copy.pc - p->image, copy.recovery_entry - p->image)) {
        return KERR_INVALID;
    }
    if (p->guard.recovery_entry || p->caught.reason) {
        return KERR_BUSY;
    }
    p->guard = copy;
    return 0;
}

static int32_t take(const uint32_t *a)
{
    PProcess *p = protected_current();

    if (!p->caught.reason) {
        return KERR_NOT_FOUND;
    }
    if (user_copy_out(a[0], &p->caught, sizeof p->caught)) {
        return KERR_FAULT;
    }
    p->caught.reason = 0;
    return 0;
}

bool protected_recover(PProcess *p)
{
    uint32_t *frame = p->frame;
    uint32_t reason = frame[PFRAME_REASON];

    if (p->status != MMU_STATUS_SYSCALL || !p->guard.recovery_entry || p->guard.pc != frame[PFRAME_PC] ||
        reason > 31 || !(p->guard.reason_mask & (1u << reason))) {
        return false;
    }
    p->caught.reason = reason;
    p->caught.pc = frame[PFRAME_PC];
    p->caught.npc = frame[PFRAME_NPC];
    p->caught.dsp = frame[PFRAME_DSP];
    p->caught.rsp = frame[PFRAME_RSP];
    p->caught.fp = frame[PFRAME_FP];
    p->caught.fault_address = frame[PFRAME_FAULT_ADDRESS];
    frame[PFRAME_PC] = p->guard.recovery_entry;
    frame[PFRAME_NPC] = frame[PFRAME_PC];
    frame[PFRAME_DSP] = PVA_DS_BASE;
    frame[PFRAME_RSP] = PVA_RS_BASE - 4u;
    frame[PFRAME_FP] = PVA_RS_BASE;
    frame[PFRAME_COUNT] = 0;
    p->guard.recovery_entry = 0;
    protected_unlock_all(p);
    return true;
}

const PService protected_native_services[] = {
    { &PagesTakeCode, 1, false, false, &code },
    { &PairArenaConfigure, 1, false, false, &configure },
    { &TrapGuard, 1, false, false, &guard },
    { &TrapTake, 1, false, false, &take },
};

const uint32_t protected_native_count = sizeof protected_native_services / sizeof protected_native_services[0];

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
