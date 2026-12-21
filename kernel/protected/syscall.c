/* Copyright (c) 2026 Enzo Reyes.
 * Licensed under the GNU General Public License, version 3 or any later version.
 * Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
 * See LICENSE for the terms governing use, modification, and redistribution.
 */

#include "protected.h"
#include "../driver_request.h"
#include "../input.h"
#include "../ipc.h"
#include "../vcon.h"
#include "../seq_internal.h"

/* The system call dispatcher (spec/abi/kernel-v16.md#system-calls). SYSCALL leaves user mode
 * with the live operands saved in the frame: the service number on top and, below it, the
 * arguments the caller passed, oldest first, since a v7 callee starts with only its arguments live
 * and the stub pushes the number. Service n is kernel export n. The dispatcher consumes every
 * live word and leaves exactly one, the result, then the continuation resumes at NPC. A service
 * number that is no export, an export protected programs may not call and a call with the wrong
 * number of argument words each return an error word. None ends the caller.
 *
 * The user exit vector first offers every system call to protected_fast_syscall, on the exit
 * frame itself. A fast service, or any error, is answered there and the frame RESUMEd in place.
 * Every other call is performed by protected_syscall in the restarted task (exit.c). */

/* The service number of a call that pushed none: no export has it. */
#define NO_NUMBER 0xFFFFFFFFu

/* The number on top of frame's count live operands: the call's service number. */
#define NUMBER_OF(frame, count) ((count) != 0 ? (frame)[PFRAME_OPERANDS - 1u + (count)] : NO_NUMBER)

/* The service of number, or NULL, read once from the table. */
#define SERVICE_OF(number) ((number) < PSERVICES ? protected_services[number] : NULL)

/* Makes the continuation in frame return result after the SYSCALL. The arguments are read where
 * RESUME will find the result, which nothing else writes before the next exit. A macro, so the
 * fast path makes no call for it. */
#define FINISH(frame, result)                                                                     \
    (protected_stats.syscalls++, (frame)[PFRAME_COUNT] = 1,                                       \
     (frame)[PFRAME_OPERANDS] = (uint32_t)(result), (frame)[PFRAME_PC] = (frame)[PFRAME_NPC])

/* A read-only empty poll may return before rebuilding a supervisor
 * stack. Keep invalid handles, pending messages and demand faults on
 * the usual path, including the original output-buffer error order. */
static bool empty_poll(const uint32_t *args)
{
    uint32_t out = args[1];

    return args[2] == MSG_POLL && (out & (PAGE_SIZE - 1u)) <= PAGE_SIZE - sizeof(KMessage) &&
           protected_translate(protected_current(), out, PTE_V | PTE_U | PTE_W) &&
           ipc_poll_empty(args[0]);
}

/* PATCH can take the short path only with a single resident input
 * page. Stage first, then use the same validation as the slow path. */
static bool fast_patch(const uint32_t *args, int32_t *result)
{
    uint32_t pairs[2u * GFX_PATCH_MAX];
    uint32_t va = args[2], count = args[3];

    if (!count || count > GFX_PATCH_MAX || (va & 3u) || (va & (PAGE_SIZE - 1u)) > PAGE_SIZE - 8u * count) {
        return false;
    }
    uint32_t src = protected_translate(protected_current(), va, PTE_V | PTE_U);
    if (!src) {
        return false;
    }
    if (__builtin_movew(pairs, (const uint32_t *)src, 2u * count)) {
        return false;
    }
    *result = gfx_apply_patch(pairs, count, args[4]);
    return true;
}

/* A resident descriptor fits entirely in one mapped page. Other sources
 * take the normal copy_in path. No writes occur before the route check. */
static bool fast_sprite(const uint32_t *args, int32_t *result)
{
    uint32_t va = args[2];

    if ((va & 3u) || (va & (PAGE_SIZE - 1u)) > PAGE_SIZE - 64u) {
        return false;
    }
    uint32_t src = protected_translate(protected_current(), va, PTE_V | PTE_U);
    if (!src) {
        return false;
    }
    *result = gfx_apply_sprite((const uint32_t *)src, args[3], args[4]);
    return true;
}

static bool idle_input(void)
{
    return !input_paused && !PipeInput() && !*CONS32_INPUT_COUNT &&
           !input_ready(vcon_caller()->id, TaskId(), false);
}

/* These operations never sleep or fault in memory on the exit stack. */
static bool fast_graphics(const uint32_t *a, int32_t *result)
{
    switch (a[1]) {
    case GFX_REQUEST_SESSION:
    case GFX_REQUEST_FENCE:
    case GFX_REQUEST_POLL:
    case GFX_REQUEST_GATES:
    case GFX_REQUEST_ROUTE:
        *result = gfx_requests.ops[a[1]](a[2], a[3], a[4]);
        return true;
    case GFX_REQUEST_PATCH:
        return fast_patch(a, result);
    case GFX_REQUEST_SPRITE:
        return fast_sprite(a, result);
    case GFX_REQUEST_GLYPH_ROWS:
        *result = protected_glyph_rows(a + 2);
        return true;
    case GFX_REQUEST_SETTLE:
        *result = gfx_settle(a[2], a[3], a[4]);
        return true;
    case GFX_REQUEST_TAKE:
        *result = gfx_take_part(a[2], a[3], a[4]);
        return true;
    case GFX_REQUEST_BANK:
        *result = protected_bank(a + 2);
        return true;
    case GFX_REQUEST_RAW:
        *result = protected_raw(a + 2);
        return true;
    case GFX_REQUEST_SUBMIT:
        *result = protected_submit(a + 2);
        return true;
    case GFX_REQUEST_PUSH:
        *result = protected_push_rows(a + 2);
        return true;
    default:
        return false;
    }
}

/* Like ConChanged, the vector samples the console with interrupts already
 * disabled. Only use this path when both output words are resident. */
static bool fast_cursor(uint32_t *frame, int32_t *result)
{
    uint32_t x = frame[PFRAME_OPERANDS + 1u], y = frame[PFRAME_OPERANDS + 2u];
    PProcess *p = protected_current();
    if (!x || !y || ((x | y) & 3u)) {
        return false;
    }
    x = protected_translate(p, x, PTE_V | PTE_U | PTE_W);
    y = protected_translate(p, y, PTE_V | PTE_U | PTE_W);
    if (!x || !y) {
        return false;
    }
    VConsole *c = vcon_get(frame[PFRAME_OPERANDS]);
    *result = KERR_INVALID;
    if (c) {
        *(int32_t *)x = c->cursor_x;
        *(int32_t *)y = c->cursor_y;
        *result = 0;
    }
    return true;
}

/* Answers the system call in frame if it needs no task context: an error, or a fast service.
 * Returns false, with frame unchanged, for a call protected_syscall must perform. This is the
 * fast path: the table is read once and only the service, or the error lookup, is called. */
bool protected_fast_syscall(uint32_t *frame)
{
    uint32_t count = frame[PFRAME_COUNT];
    uint32_t number = NUMBER_OF(frame, count);
    const PService *service = SERVICE_OF(number);
    int32_t result;

    if (frame[PFRAME_REASON] != TRAP_SYSCALL) {
        return false;
    }
    PPROBE_SERVICE(number);
    if (service == NULL || service->args != count - 1u) {
        result = protected_service_error(number);
    } else if (service->fast) {
        PPROBE(PPROBE_CALL);
        result = service->call(&frame[PFRAME_OPERANDS]);
        PPROBE(PPROBE_RETURNED);
    } else if (service->export == &DriverRequest && frame[PFRAME_OPERANDS] == DRIVER_GRAPHICS) {
        if (!fast_graphics(frame + PFRAME_OPERANDS, &result)) {
            return false;
        }
    } else if (service->export == &DriverRequest && frame[PFRAME_OPERANDS] == DRIVER_INPUT &&
               frame[PFRAME_OPERANDS + 1u] == INPUT_REQUEST_IDLE_EDGE) {
        result = idle_input() ? (int32_t)TimeEdges() : 0;
    } else if (service->export == &MsgReceive && empty_poll(frame + PFRAME_OPERANDS)) {
        result = KERR_BUSY;
    } else if ((service->export == &EventAvail || service->export == &KeyAvail) &&
               idle_input()) {
        /* No drain, character discard or interrupt state change. */
        result = 0;
    } else if (service->export == &ConCursor) {
        if (!fast_cursor(frame, &result)) {
            return false;
        }
    } else if (service->export == &TaskInfo) {
        uint32_t out = frame[PFRAME_OPERANDS + 1u];
        if ((out & 3u) || (out & (PAGE_SIZE - 1u)) > PAGE_SIZE - sizeof(KTaskInfo)) {
            return false;
        }
        uint32_t dst = protected_translate(protected_current(), out, PTE_V | PTE_U | PTE_W);
        if (!dst) {
            return false;
        }
        result = protected_task_info((int32_t)frame[PFRAME_OPERANDS], (KTaskInfo *)dst);
    } else if (service->export == &SeqStatus) {
        uint32_t out = frame[PFRAME_OPERANDS + 1u];
        uint32_t dst = protected_translate(protected_current(), out, PTE_V | PTE_U | PTE_W);

        if (!dst || (out & 3u) || (out & (PAGE_SIZE - 1u)) > PAGE_SIZE - sizeof(SeqStatusInfo)) {
            return false;
        }
        SeqJob *job = seq_find(frame[PFRAME_OPERANDS]);
        result = KERR_INVALID;
        if (job) {
            SeqStatusInfo info;
            seq_status_read(job, &info);
            info.error_address = 0;
            __builtin_movew((uint32_t *)dst, (const uint32_t *)&info, sizeof info / 4u);
            result = 0;
        }
    } else if (service->export == &TimeEdges64) {
        /* Only resident aligned outputs can be written on this stack. A missing
         * page must take the normal path before the clock is sampled. */
        uint32_t hi = frame[PFRAME_OPERANDS], lo = frame[PFRAME_OPERANDS + 1u];
        if ((hi | lo) & 3u) {
            return false;
        }
        PProcess *p = protected_current();
        hi = protected_translate(p, hi, PTE_V | PTE_U | PTE_W);
        lo = protected_translate(p, lo, PTE_V | PTE_U | PTE_W);
        if (!hi || !lo) {
            return false;
        }
        result = TimeEdges64((uint32_t *)hi, (uint32_t *)lo);
    } else if (service->export == &DriverRequest &&
               ((frame[PFRAME_OPERANDS] == DRIVER_SEQUENCER &&
                 frame[PFRAME_OPERANDS + 1u] == SEQ_REQUEST_STATE) ||
                (frame[PFRAME_OPERANDS] == DRIVER_SOUND && frame[PFRAME_OPERANDS + 1u] == SOUND_REQUEST_STEP))) {
        /* These queries neither copy buffers nor allocate or wait. */
        result = service->call(&frame[PFRAME_OPERANDS]);
    } else if ((service->export == &ProgramLock || service->export == &ProgramUnlock) &&
               protected_try_lock(service->export == &ProgramLock)) {
        result = 0;
    } else {
        return false;
    }
    FINISH(frame, result);
    return true;
}

/* Performs the system call saved in process's frame as the running task, which may block. */
void protected_syscall(PProcess *process)
{
    uint32_t *frame = process->frame;
    uint32_t count = frame[PFRAME_COUNT];
    uint32_t number = NUMBER_OF(frame, count);
    const PService *service = SERVICE_OF(number);
    int32_t result;

    PPROBE_SERVICE(number);
    if (service == NULL || service->args != count - 1u) {
        result = protected_service_error(number);
    } else {
        PPROBE(PPROBE_CALL);
        result = service->call(&frame[PFRAME_OPERANDS]);
        PPROBE(PPROBE_RETURNED);
    }
    FINISH(frame, result);
}

// SPDX-FileCopyrightText: 2026 Enzo Reyes
// SPDX-License-Identifier: GPL-3.0-or-later
